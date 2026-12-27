// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.cc

#include "mitto/style/style_cascade.h"

#include <stdint.h>

#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "mitto/css/css_counter_content_value.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_invalid_variable_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_scoped_keyword_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/property_registration.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/style/anchor_evaluator.h"
#include "mitto/style/cascade_expansion.h"
#include "mitto/style/css_flip_revert_value.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/active_interpolations.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/interpolation/interpolation_environment.h"
#include "mitto/style/logical_property.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/try_value_flips.h"

namespace mitto {

namespace {

scoped_refptr<const CssValue> Unset() {
  return base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kUnset);
}

bool IsKeyword(const CssValue& value, CssValueId id) {
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(&value);
  return keyword && keyword->value_id() == id;
}

// CSSValue::EnsureScopedValue(): Blink gives math the tree of its sheet, also
// in a plain list, but no math in a color, a function or another value.
bool TakesTree(const CssValue& value) {
  if (value.type() == CssValue::Type::kValueList) {
    return std::ranges::any_of(To<CssValueList>(value),
                               [](const scoped_refptr<const CssValue>& item) {
                                 return TakesTree(*item);
                               });
  }
  return CssMathFunctionValue::Is(value) || CssCustomIdentValue::Is(value) ||
         CssScopedKeywordValue::Is(value) || CssCounterContentValue::Is(value);
}

// `value`, which takes a tree, with what its functions find in that of `data`
// in their place.
scoped_refptr<const CssValue> WithoutTreeFunctions(
    scoped_refptr<const CssValue> value,
    const CssToLengthConversionData& data) {
  const auto* const math = DynamicTo<CssMathFunctionValue>(value.get());
  if (math && HasTreeFunctions(*math)) {
    return ResolveTreeFunctions(*math, data);
  }
  if (value->type() != CssValue::Type::kValueList) {
    return value;
  }
  const auto& list = To<CssValueList>(*value);
  CssValueList::Values items;
  items.reserve(list.size());
  for (const scoped_refptr<const CssValue>& item : list) {
    items.push_back(WithoutTreeFunctions(item, data));
  }
  return base::MakeRefCounted<CssValueList>(list.separator(), std::move(items));
}

// The origin that `revert` in a declaration of `origin` goes back to.
CascadeOrigin TargetOriginForRevert(CascadeOrigin origin) {
  switch (origin) {
    case CascadeOrigin::kNone:
    case CascadeOrigin::kTransition:
      NOTREACHED();
    case CascadeOrigin::kUserAgent:
      return CascadeOrigin::kNone;
    case CascadeOrigin::kUser:
      return CascadeOrigin::kUserAgent;
    case CascadeOrigin::kAuthorPresentationalHint:
    case CascadeOrigin::kAuthor:
    case CascadeOrigin::kAnimation:
      return CascadeOrigin::kUser;
  }
}

}  // namespace

StyleCascade::StyleCascade(const MatchResult& match_result,
                           StyleResolverState& state)
    : match_result_(match_result), state_(state) {}

StyleCascade::~StyleCascade() = default;

void StyleCascade::Apply() {
  Collect();
  ApplyCollected();
}

void StyleCascade::ApplyInterpolations(
    const ComputedStyle& base_style,
    const ActiveInterpolations& interpolations) {
  DCHECK(!interpolations_);
  base_style_ = &base_style;
  interpolations_ = &interpolations;
  map_.ClearApplied();
  CollectInterpolations();
  state_.BeginSecondCascade();
  ApplyCollected();
}

InterpolationWay StyleCascade::FindInterpolationWay(
    const CssPropertyRef& property,
    const KeyframeValue& start,
    const KeyframeValue& end,
    const ComputedStyle& base_style) {
  CascadeResolver resolver;
  InterpolationEnvironment environment(property, base_style, state_, *this,
                                       resolver);
  return mitto::FindInterpolationWay(start, end, environment);
}

StyleCascade::Value StyleCascade::ResolveKeyframeValue(
    const CssPropertyRef& property,
    const CssValue& value,
    StyleTreeId tree,
    CascadeResolver& resolver) {
  const base::AutoReset<std::optional<const Node*>> reset_tree(
      &anchor_functions_tree_, std::nullopt);
  const Node* const tree_root = state_.element().FindTreeRoot(tree);
  CascadeOrigin origin = CascadeOrigin::kAnimation;
  Value resolved = Resolve(property, value, tree_root, CascadePriority(origin),
                           origin, resolver);
  // The values of all keyframes are applied together, so each asks its own tree
  // here, which is another one for what `revert-layer` goes back to.
  if (TakesTree(*resolved) && (tree_root || anchor_functions_tree_)) {
    state_.SetValueTree(anchor_functions_tree_.value_or(tree_root));
    resolved = WithoutTreeFunctions(std::move(resolved),
                                    state_.LengthConversionData());
  }
  // Working out a reference may have left that of another value.
  state_.SetValueTree(nullptr);
  if (const auto* const invalid =
          DynamicTo<CssInvalidVariableValue>(resolved)) {
    return invalid->IsCyclic() ? nullptr : Unset();
  }
  return resolved;
}

void StyleCascade::ApplyKeyframeValue(const CssPropertyRef& property,
                                      const CssValue& value,
                                      StyleTreeId tree,
                                      bool is_attr_tainted) {
  state_.SetValueTree(TakesTree(value) ? state_.element().FindTreeRoot(tree)
                                       : nullptr);
  ApplyProperty(
      property, value, state_,
      {.is_animation_tainted = true, .is_attr_tainted = is_attr_tainted});
}

void StyleCascade::ApplyCollected() {
  CascadeResolver resolver;
  ApplyCascadeAffecting(resolver);
  ApplyViewportUnitAffecting(resolver);

  // The properties of the font, which the units of all others go by.
  ApplyHighPriority(resolver);
  state_.UpdateFont();
  LookupAndApply(CssPropertyRef(CssPropertyId::kLineHeight), resolver);
  state_.UpdateLineHeight();

  ApplyWideOverlapping(resolver);
  ApplyOthers(resolver);

  const CssProperty::Flags author_flags = resolver.author_flags();
  if (author_flags & CssProperty::kBackground) {
    state_.builder().SetHasAuthorBackground();
  }
  if (author_flags & CssProperty::kBorder) {
    state_.builder().SetHasAuthorBorder();
  }
  if (author_flags & CssProperty::kBorderRadius) {
    state_.builder().SetHasAuthorBorderRadius();
  }
  if (author_flags & CssProperty::kHighlightColors) {
    state_.builder().SetHasAuthorHighlightColors();
  }
  if (state_.length_conversion_flags() &
      CssToLengthConversionData::kGlyphRelative) {
    state_.builder().SetHasGlyphRelativeUnits();
  }
}

void StyleCascade::Collect() {
  if (effective_zoom_changed_) {
    AddExplicitDefaults();
  }
  size_t index = 0;
  for (const MatchedProperties& matched :
       match_result_.GetMatchedProperties()) {
    ExpandCascade(
        matched, index++, state_.features(),
        [this](const CssPropertyRef& property, CascadePriority priority) {
          map_.Add(PhysicalProperty(property), priority);
        });
  }
  CollectInterpolations();
}

void StyleCascade::CollectInterpolations() {
  if (!interpolations_) {
    return;
  }
  uint16_t index = 0;
  for (const ActiveInterpolations::Stack& stack : interpolations_->Stacks()) {
    const uint16_t declaration_index = index++;
    const CssPropertyName& name = stack.front()->property;
    if (state_.pseudo_id() == kPseudoIdMarker &&
        !CssProperty::Get(name.id()).Has(CssProperty::kValidForMarker)) {
      continue;
    }
    // Of two properties that overlap, the one with the higher ID wins.
    map_.Add(PhysicalProperty(name.IsCustomProperty()
                                  ? CssPropertyRef(name.custom_property_name())
                                  : CssPropertyRef(name.id())),
             CascadePriority(CascadePriority::Declaration{
                 .origin = interpolations_->IsTransition(declaration_index)
                               ? CascadeOrigin::kTransition
                               : CascadeOrigin::kAnimation,
                 .rule_index = static_cast<uint16_t>(name.id()),
                 .declaration_index = declaration_index}));
  }
}

void StyleCascade::AddExplicitDefaults() {
  static constexpr CssPropertyId kProperties[] = {
      CssPropertyId::kBorderTopWidth,
      CssPropertyId::kBorderRightWidth,
      CssPropertyId::kBorderBottomWidth,
      CssPropertyId::kBorderLeftWidth,
      CssPropertyId::kOutlineWidth,
      CssPropertyId::kColumnRuleWidth,
      CssPropertyId::kRowRuleWidth,
      CssPropertyId::kLetterSpacing,
      CssPropertyId::kLineHeight,
      CssPropertyId::kStrokeDasharray,
      CssPropertyId::kStrokeDashoffset,
      CssPropertyId::kTextIndent,
      CssPropertyId::kTextShadow,
      CssPropertyId::kTextUnderlineOffset,
      CssPropertyId::kWebkitTextStrokeWidth,
      CssPropertyId::kWebkitBorderHorizontalSpacing,
      CssPropertyId::kWebkitBorderVerticalSpacing,
      CssPropertyId::kWordSpacing,
  };
  for (const CssPropertyId id : kProperties) {
    map_.Add(CssPropertyRef(id), CascadePriority({}));
  }
}

void StyleCascade::ApplyCascadeAffecting(CascadeResolver& resolver) {
  const ComputedStyleBuilder& builder = state_.builder();
  const TextDirection direction = builder.Direction();
  const WritingMode writing_mode = builder.GetWritingMode();
  const float effective_zoom = builder.EffectiveZoom();

  LookupAndApply(CssPropertyRef(CssPropertyId::kDirection), resolver);
  LookupAndApply(CssPropertyRef(CssPropertyId::kWritingMode), resolver);
  LookupAndApply(CssPropertyRef(CssPropertyId::kZoom), resolver);

  effective_zoom_changed_ = effective_zoom != builder.EffectiveZoom();
  if (effective_zoom_changed_ ||
      (has_surrogates_ && (direction != builder.Direction() ||
                           writing_mode != builder.GetWritingMode()))) {
    map_.Reset();
    Collect();
  }
}

void StyleCascade::ApplyViewportUnitAffecting(CascadeResolver& resolver) {
  // Scrollbars with a style of their own can be of any width.
  if (!state_.is_root_element() || state_.is_for_pseudo_element() ||
      match_result_.PseudoElementStyles().Has(kPseudoIdScrollbar)) {
    return;
  }
  LookupAndApply(CssPropertyRef(CssPropertyId::kOverflowX), resolver);
  LookupAndApply(CssPropertyRef(CssPropertyId::kOverflowY), resolver);
  LookupAndApply(CssPropertyRef(CssPropertyId::kScrollbarGutter), resolver);
  LookupAndApply(CssPropertyRef(CssPropertyId::kScrollbarWidth), resolver);
  state_.SubtractScrollbarsFromViewport();
}

void StyleCascade::ApplyHighPriority(CascadeResolver& resolver) {
  map_.Longhands().ForEachOfHighPriority(
      [&](CssPropertyId id) { LookupAndApply(CssPropertyRef(id), resolver); });
}

void StyleCascade::ApplyWideOverlapping(CascadeResolver& resolver) {
  // Applies `id`, and leaves out those of `covered` that it wins over.
  const auto apply = [&](CssPropertyId id,
                         base::span<const CssPropertyId> covered) {
    const CssPropertyRef property(id);
    const CascadePriority* const priority = map_.Find(property);
    if (!priority) {
      return;
    }
    LookupAndApply(property, resolver);
    for (const CssPropertyId covered_id : covered) {
      CascadePriority* const other = map_.Find(CssPropertyRef(covered_id));
      if (other && *other < *priority) {
        other->SetIsApplied(true);
      }
    }
  };
  apply(CssPropertyId::kWebkitBorderImage,
        ShorthandForProperty(CssPropertyId::kBorderImage, state_.features())
            .longhands);
  apply(CssPropertyId::kPerspectiveOrigin,
        std::array{CssPropertyId::kWebkitPerspectiveOriginX,
                   CssPropertyId::kWebkitPerspectiveOriginY});
  apply(CssPropertyId::kTransformOrigin,
        std::array{CssPropertyId::kWebkitTransformOriginX,
                   CssPropertyId::kWebkitTransformOriginY,
                   CssPropertyId::kWebkitTransformOriginZ});
  apply(CssPropertyId::kVerticalAlign,
        std::array{CssPropertyId::kBaselineSource});
  apply(CssPropertyId::kWebkitBoxDecorationBreak,
        std::array{CssPropertyId::kBoxDecorationBreak});
}

void StyleCascade::ApplyOthers(CascadeResolver& resolver) {
  map_.Longhands().ForEachOther(
      [&](CssPropertyId id) { LookupAndApply(CssPropertyRef(id), resolver); });
  map_.ForEachCustomProperty([&](const CssPropertyRef& property) {
    LookupAndApply(property, resolver);
  });
}

void StyleCascade::LookupAndApply(const CssPropertyRef& property,
                                  CascadeResolver& resolver) {
  DCHECK(!resolver.IsLocked(property));
  CascadePriority* const priority = map_.Find(property);
  if (!priority || priority->IsApplied()) {
    return;
  }
  if (interpolations_ && property.Flags() & CssProperty::kAnimation) {
    return;
  }
  priority->SetIsApplied(true);
  const AnchorEvaluator::Scope anchor_scope(property.id(),
                                            state_.anchor_evaluator());
  CascadeOrigin origin = priority->Origin();
  if (origin == CascadeOrigin::kAnimation ||
      origin == CascadeOrigin::kTransition) {
    ApplyInterpolationsOf(property, *priority, resolver);
    return;
  }
  // Resolving it can apply another property first.
  const base::AutoReset<std::optional<const Node*>> reset_tree(
      &anchor_functions_tree_, std::nullopt);
  const Node* const tree = TreeOf(*priority);
  const Value value = Resolve(
      property, origin == CascadeOrigin::kNone ? *Unset() : ValueAt(*priority),
      tree, *priority, origin, resolver);
  // EnsureScopedValue(): this declaration's tree also for the value of another
  // rule that it reverts to, but for anchor functions, which have one already.
  state_.SetValueTree(
      anchor_functions_tree_.value_or(TakesTree(*value) ? tree : nullptr));
  ApplyProperty(property, *value, state_);
}

void StyleCascade::ApplyInterpolationsOf(const CssPropertyRef& property,
                                         CascadePriority priority,
                                         CascadeResolver& resolver) {
  state_.SetValueTree(nullptr);
  InterpolationEnvironment environment(property, *base_style_, state_, *this,
                                       resolver);
  ApplyInterpolationStack(
      interpolations_->Stacks()[priority.DeclarationIndex()], environment);
}

StyleCascade::Value StyleCascade::Resolve(const CssPropertyRef& property,
                                          const CssValue& value,
                                          const Node* tree,
                                          CascadePriority priority,
                                          CascadeOrigin& origin,
                                          CascadeResolver& resolver) {
  Value result = ResolveSubstitutions(property, value, tree, resolver);
  if (IsKeyword(*result, CssValueId::kRevert)) {
    const CascadeOrigin target = TargetOriginForRevert(origin);
    return ResolveRevertTo(target == CascadeOrigin::kNone
                               ? nullptr
                               : map_.FindOrigin(property, target),
                           property, priority, origin, resolver);
  }
  // The styles of @position-try are only for what layout takes out of the
  // flow.
  const EPosition position = state_.builder().GetPosition();
  const bool is_unused_try_style = priority.IsTryStyle() &&
                                   position != EPosition::kAbsolute &&
                                   position != EPosition::kFixed;
  if (IsKeyword(*result, CssValueId::kRevertLayer) || is_unused_try_style) {
    return ResolveRevertTo(map_.FindRevertLayer(property, priority), property,
                           priority, origin, resolver);
  }
  if (IsKeyword(*result, CssValueId::kRevertRule)) {
    return ResolveRevertTo(map_.FindRevertRule(property, priority), property,
                           priority, origin, resolver);
  }
  if (const auto* const flip = DynamicTo<CssFlipRevertValue>(result.get())) {
    return ResolveFlipRevert(property, *flip, tree, priority, origin, resolver);
  }
  if (origin == CascadeOrigin::kAuthor) {
    resolver.AddAuthorFlags(property.Flags());
  }
  const auto* const math = DynamicTo<CssMathFunctionValue>(result.get());
  if (math && HasAnchorFunctions(*math)) {
    // ResolveMathFunction(). A flipped value has been here already, with the
    // tree of the declaration that it was in.
    if (!anchor_functions_tree_) {
      anchor_functions_tree_ = tree;
    }
    state_.SetValueTree(*anchor_functions_tree_);
    // The value of another property, which a flip takes it from, has its own
    // sides.
    const AnchorEvaluator::Scope anchor_scope(property.id(),
                                              state_.anchor_evaluator());
    if (HasInvalidAnchorFunctions(*math, state_.LengthConversionData())) {
      return Unset();
    }
  }
  return result;
}

StyleCascade::Value StyleCascade::ResolveSubstitutions(
    const CssPropertyRef& property,
    const CssValue& value,
    const Node* tree,
    CascadeResolver& resolver) {
  if (const auto* const unparsed =
          DynamicTo<CssUnparsedDeclarationValue>(&value)) {
    return property.IsCustomProperty()
               ? ResolveCustomProperty(property, *unparsed, tree, resolver)
               : ResolveVariableReference(property, *unparsed, tree, resolver);
  }
  if (const auto* const pending =
          DynamicTo<CssPendingSubstitutionValue>(&value)) {
    return ResolvePendingSubstitution(property, *pending, tree, resolver);
  }
  return base::WrapRefCounted(&value);
}

StyleCascade::Value StyleCascade::ResolveCustomProperty(
    const CssPropertyRef& property,
    const CssUnparsedDeclarationValue& declaration,
    const Node* tree,
    CascadeResolver& resolver) {
  const CascadeResolver::AutoLock lock(property, resolver);
  const CssVariableData& data = declaration.VariableData();
  const CssParserContext& context = ParserContextOf(declaration);
  scoped_refptr<const CssVariableData> resolved =
      data.NeedsVariableResolution()
          ? ResolveVariableData(data, {.tree = tree, .context = context},
                                resolver)
          : base::WrapRefCounted(&data);
  if (resolved) {
    DetectCyclesOfUnits(property, *resolved, resolver);
  }
  if (resolver.InCycle()) {
    return base::MakeRefCounted<CssInvalidVariableValue>(
        CssInvalidVariableValue::Reason::kCyclic);
  }
  if (!resolved) {
    return base::MakeRefCounted<CssInvalidVariableValue>();
  }
  if (resolved == &data) {
    return base::WrapRefCounted(&declaration);
  }

  // A keyword from a variable or its fallback counts as one too.
  CssTokenStream stream(resolved->OriginalText());
  stream.ConsumeWhitespace();
  bool important = false;
  if (Value keyword = CssPropertyParser::ConsumeCssWideKeyword(
          stream, context, /*allow_important_annotation=*/false, important)) {
    return keyword;
  }
  return base::MakeRefCounted<CssUnparsedDeclarationValue>(std::move(resolved),
                                                           &context);
}

void StyleCascade::DetectCyclesOfUnits(const CssPropertyRef& property,
                                       const CssVariableData& data,
                                       CascadeResolver& resolver) const {
  using Feature = CssVariableData::Feature;
  const PropertyRegistration* const registration =
      state_.Registration(property.custom_property_name());
  if (!registration) {
    return;
  }
  const bool has_line_height_units =
      data.features().Has(Feature::kLineHeightUnits);
  // HasFontSizeDependency().
  if (!registration->Syntax().IsUniversal() &&
      (has_line_height_units || data.features().Has(Feature::kFontUnits) ||
       (state_.is_root_element() &&
        data.features().Has(Feature::kRootFontUnits)))) {
    resolver.DetectCycle(CssPropertyRef(CssPropertyId::kFontSize));
  }
  // HasLineHeightDependency(), which goes for tokens without a type too.
  if (has_line_height_units) {
    resolver.DetectCycle(CssPropertyRef(CssPropertyId::kLineHeight));
  }
}

StyleCascade::Value StyleCascade::ResolveVariableReference(
    const CssPropertyRef& property,
    const CssUnparsedDeclarationValue& value,
    const Node* tree,
    CascadeResolver& resolver) {
  const CascadeResolver::AutoLock lock(property, resolver);
  state_.builder().SetHasVariableReference();
  const CssParserContext& context = ParserContextOf(value);
  CssTokenSequence sequence;
  CssTokenStream stream(value.VariableData().OriginalText());
  if (ResolveTokensInto(stream, {.tree = tree, .context = context}, resolver,
                        CssTokenType::kEndOfFile, sequence)) {
    CssTokenStream resolved(sequence.Text(), &sequence.AttrTaintRanges());
    if (Value parsed = CssPropertyParser::ParseSingleValue(property.id(),
                                                           resolved, context)) {
      return parsed;
    }
  }
  return Unset();
}

StyleCascade::Value StyleCascade::ResolvePendingSubstitution(
    const CssPropertyRef& property,
    const CssPendingSubstitutionValue& value,
    const Node* tree,
    CascadeResolver& resolver) {
  const CascadeResolver::AutoLock lock(property, resolver);
  state_.builder().SetHasVariableReference();
  CascadeResolver::ShorthandCache& cache = resolver.shorthand_cache();
  if (cache.value.get() != &value) {
    const CssUnparsedDeclarationValue& shorthand = value.ShorthandValue();
    const CssParserContext& context = ParserContextOf(shorthand);
    CssTokenSequence sequence;
    CssTokenStream stream(shorthand.VariableData().OriginalText());
    if (!ResolveTokensInto(stream, {.tree = tree, .context = context}, resolver,
                           CssTokenType::kEndOfFile, sequence)) {
      return Unset();
    }
    CssTokenStream resolved(sequence.Text(), &sequence.AttrTaintRanges());
    std::vector<CssPropertyValue> longhands;
    if (!CssPropertyParser::ParseValue(
            value.ShorthandPropertyId(), /*allow_important_annotation=*/false,
            resolved, context, longhands, CssDeclarationHolder::kStyle)) {
      return Unset();
    }
    cache.value = base::WrapRefCounted(&value);
    cache.longhands = std::move(longhands);
  }
  for (const CssPropertyValue& longhand : cache.longhands) {
    if (PhysicalProperty(CssPropertyRef(longhand.PropertyId())) == property) {
      return longhand.ValueRef();
    }
  }
  return Unset();
}

StyleCascade::Value StyleCascade::ResolveFlipRevert(
    const CssPropertyRef& property,
    const CssFlipRevertValue& value,
    const Node* tree,
    CascadePriority priority,
    CascadeOrigin& origin,
    CascadeResolver& resolver) {
  const CssPropertyRef from =
      PhysicalProperty(CssPropertyRef(value.property_id()));
  const Value unflipped = ResolveRevertTo(map_.FindRevertLayer(from, priority),
                                          from, priority, origin, resolver);
  // Only layout sets one, for a box that it has an evaluator for.
  const Value flipped = TryValueFlips::FlipValue(
      from.id(), *unflipped, value.transform(),
      state_.anchor_evaluator()->ContainerWritingDirection());
  return Resolve(property, *flipped, tree, priority, origin, resolver);
}

StyleCascade::Value StyleCascade::ResolveRevertTo(
    const CascadePriority* to,
    const CssPropertyRef& property,
    CascadePriority priority,
    CascadeOrigin& origin,
    CascadeResolver& resolver) {
  if (!to || !to->HasOrigin() || *to >= priority) {
    origin = CascadeOrigin::kNone;
    return Unset();
  }
  origin = to->Origin();
  return Resolve(property, ValueAt(*to), TreeOf(*to), *to, origin, resolver);
}

const CssValue& StyleCascade::ValueAt(CascadePriority priority) const {
  return match_result_.GetMatchedProperties()[priority.RuleIndex()]
      .properties->Properties()[priority.DeclarationIndex()]
      .Value();
}

const Node* StyleCascade::TreeOf(CascadePriority priority) const {
  switch (priority.Origin()) {
    case CascadeOrigin::kAuthor:
      return match_result_.TreeRootFromTreeOrder(
          match_result_.GetMatchedProperties()[priority.RuleIndex()]
              .tree_order);
    case CascadeOrigin::kAuthorPresentationalHint:
      return state_.element().Document();
    default:
      return nullptr;
  }
}

const CssParserContext& StyleCascade::ParserContextOf(
    const CssUnparsedDeclarationValue& value) const {
  return value.ParserContext() ? *value.ParserContext()
                               : *DefaultCssParserContext();
}

CssPropertyRef StyleCascade::PhysicalProperty(const CssPropertyRef& property) {
  if (!property.Get().Has(CssProperty::kSurrogate)) {
    return property;
  }
  has_surrogates_ = true;
  return CssPropertyRef(ResolveSurrogate(property.Get(),
                                         state_.builder().GetWritingMode(),
                                         state_.builder().Direction()));
}

}  // namespace mitto
