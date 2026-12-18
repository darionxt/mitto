// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade.cc

#include "mitto/style/style_cascade.h"

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "mitto/css/css_invalid_variable_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/style/cascade_expansion.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/environment_variables.h"
#include "mitto/style/logical_property.h"
#include "mitto/style/style_builder.h"

namespace mitto {

namespace {

scoped_refptr<const CssValue> Unset() {
  return base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kUnset);
}

bool IsKeyword(const CssValue& value, CssValueId id) {
  const auto* const keyword = DynamicTo<CssWideKeywordValue>(&value);
  return keyword && keyword->value_id() == id;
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

// The name at the start of the arguments of var() or env(), which the parser
// has checked.
std::u16string ConsumeVariableName(CssTokenStream& stream) {
  stream.ConsumeWhitespace();
  CssToken token = stream.ConsumeIncludingWhitespace();
  CHECK(token.type == CssTokenType::kIdent);
  return std::move(token.value);
}

}  // namespace

StyleCascade::StyleCascade(const MatchResult& match_result,
                           StyleResolverState& state)
    : match_result_(match_result), state_(state) {}

StyleCascade::~StyleCascade() = default;

void StyleCascade::Apply() {
  Collect();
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
  priority->SetIsApplied(true);
  CascadeOrigin origin = priority->Origin();
  const Value value = Resolve(
      property, origin == CascadeOrigin::kNone ? *Unset() : ValueAt(*priority),
      *priority, origin, resolver);
  ApplyProperty(property, *value, state_);
}

StyleCascade::Value StyleCascade::Resolve(const CssPropertyRef& property,
                                          const CssValue& value,
                                          CascadePriority priority,
                                          CascadeOrigin& origin,
                                          CascadeResolver& resolver) {
  Value result = ResolveSubstitutions(property, value, resolver);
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
  if (origin == CascadeOrigin::kAuthor) {
    resolver.AddAuthorFlags(property.Flags());
  }
  if (const auto* const math = DynamicTo<CssMathFunctionValue>(result.get());
      math && HasInvalidAnchorFunctions(*math, state_.LengthConversionData())) {
    return Unset();
  }
  return result;
}

StyleCascade::Value StyleCascade::ResolveSubstitutions(
    const CssPropertyRef& property,
    const CssValue& value,
    CascadeResolver& resolver) {
  if (const auto* const unparsed =
          DynamicTo<CssUnparsedDeclarationValue>(&value)) {
    return property.IsCustomProperty()
               ? ResolveCustomProperty(property, *unparsed, resolver)
               : ResolveVariableReference(property, *unparsed, resolver);
  }
  if (const auto* const pending =
          DynamicTo<CssPendingSubstitutionValue>(&value)) {
    return ResolvePendingSubstitution(property, *pending, resolver);
  }
  return base::WrapRefCounted(&value);
}

StyleCascade::Value StyleCascade::ResolveCustomProperty(
    const CssPropertyRef& property,
    const CssUnparsedDeclarationValue& declaration,
    CascadeResolver& resolver) {
  const CascadeResolver::AutoLock lock(property, resolver);
  const CssVariableData& data = declaration.VariableData();
  if (!data.NeedsVariableResolution()) {
    return base::WrapRefCounted(&declaration);
  }
  CssTokenSequence sequence(data);
  CssTokenStream stream(data.OriginalText());
  const bool is_valid =
      ResolveTokensInto(stream, resolver, CssTokenType::kEndOfFile, sequence);
  if (resolver.InCycle()) {
    return base::MakeRefCounted<CssInvalidVariableValue>(
        CssInvalidVariableValue::Reason::kCyclic);
  }
  if (!is_valid ||
      sequence.Text().size() > CssVariableData::kMaxVariableLength) {
    return base::MakeRefCounted<CssInvalidVariableValue>();
  }

  // A keyword from a variable or its fallback counts as one too.
  const CssParserContext& context = ParserContextOf(declaration);
  CssTokenStream resolved(sequence.Text());
  resolved.ConsumeWhitespace();
  bool important = false;
  if (Value keyword = CssPropertyParser::ConsumeCssWideKeyword(
          resolved, context, /*allow_important_annotation=*/false, important)) {
    return keyword;
  }
  return base::MakeRefCounted<CssUnparsedDeclarationValue>(
      sequence.BuildVariableData(), &context);
}

StyleCascade::Value StyleCascade::ResolveVariableReference(
    const CssPropertyRef& property,
    const CssUnparsedDeclarationValue& value,
    CascadeResolver& resolver) {
  const CascadeResolver::AutoLock lock(property, resolver);
  state_.builder().SetHasVariableReference();
  CssTokenSequence sequence;
  CssTokenStream stream(value.VariableData().OriginalText());
  if (ResolveTokensInto(stream, resolver, CssTokenType::kEndOfFile, sequence)) {
    CssTokenStream resolved(sequence.Text(), &sequence.AttrTaintRanges());
    if (Value parsed = CssPropertyParser::ParseSingleValue(
            property.id(), resolved, ParserContextOf(value))) {
      return parsed;
    }
  }
  return Unset();
}

StyleCascade::Value StyleCascade::ResolvePendingSubstitution(
    const CssPropertyRef& property,
    const CssPendingSubstitutionValue& value,
    CascadeResolver& resolver) {
  const CascadeResolver::AutoLock lock(property, resolver);
  state_.builder().SetHasVariableReference();
  CascadeResolver::ShorthandCache& cache = resolver.shorthand_cache();
  if (cache.value.get() != &value) {
    const CssUnparsedDeclarationValue& shorthand = value.ShorthandValue();
    CssTokenSequence sequence;
    CssTokenStream stream(shorthand.VariableData().OriginalText());
    if (!ResolveTokensInto(stream, resolver, CssTokenType::kEndOfFile,
                           sequence)) {
      return Unset();
    }
    CssTokenStream resolved(sequence.Text(), &sequence.AttrTaintRanges());
    std::vector<CssPropertyValue> longhands;
    if (!CssPropertyParser::ParseValue(
            value.ShorthandPropertyId(), /*allow_important_annotation=*/false,
            resolved, ParserContextOf(shorthand), longhands,
            CssDeclarationHolder::kStyle)) {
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
  return Resolve(property, ValueAt(*to), *to, origin, resolver);
}

bool StyleCascade::ResolveTokensInto(CssTokenStream& stream,
                                     CascadeResolver& resolver,
                                     CssTokenType stop_type,
                                     CssTokenSequence& out) {
  bool success = true;
  size_t nesting_level = 0;
  while (true) {
    const CssToken& token = stream.Peek();
    if (token.type == CssTokenType::kEndOfFile ||
        (token.type == stop_type && nesting_level == 0)) {
      break;
    }
    // A failure leaves nothing to use, but what comes after it can still close
    // a circle of references.
    switch (token.FunctionId()) {
      case CssValueId::kVar: {
        const CssTokenStream::BlockGuard guard(stream);
        success &= ResolveVarInto(stream, resolver, out);
        continue;
      }
      case CssValueId::kEnv: {
        const CssTokenStream::BlockGuard guard(stream);
        success &= ResolveEnvInto(stream, resolver, out);
        continue;
      }
      case CssValueId::kInternalAutoBase: {
        const CssTokenStream::BlockGuard guard(stream);
        success &= ResolveAutoBaseInto(stream, resolver, out);
        continue;
      }
      case CssValueId::kAttr:
      case CssValueId::kIf:
        success = false;
        break;
      default:
        // The same for a function that the page defines.
        success &= token.type != CssTokenType::kFunction ||
                   !CssVariableParser::IsValidVariableName(token.value);
        break;
    }
    if (token.block_type == CssBlockType::kBlockStart) {
      ++nesting_level;
    } else if (token.block_type == CssBlockType::kBlockEnd) {
      if (nesting_level == 0) {
        break;
      }
      --nesting_level;
    }
    const size_t start = stream.Offset();
    const CssToken& consumed = stream.ConsumeRaw();
    const size_t end = stream.Offset();
    out.Append(consumed, stream.StringRangeAt(start, end - start),
               stream.IsAttrTainted(start, end));
  }
  return success;
}

bool StyleCascade::ResolveVarInto(CssTokenStream& stream,
                                  CascadeResolver& resolver,
                                  CssTokenSequence& out) {
  const std::u16string name = ConsumeVariableName(stream);
  const CssPropertyRef property{std::u16string_view(name)};
  if (!resolver.DetectCycle(property)) {
    LookupAndApply(property, resolver);
  }
  if (resolver.InCycle()) {
    // Either this property or one that it needs is in the circle.
    return false;
  }
  return AppendDataWithFallback(state_.builder().GetVariableData(name), stream,
                                resolver, out);
}

bool StyleCascade::ResolveEnvInto(CssTokenStream& stream,
                                  CascadeResolver& resolver,
                                  CssTokenSequence& out) {
  state_.builder().SetHasEnv();
  const std::u16string name = ConsumeVariableName(stream);
  bool has_indices = false;
  while (stream.Peek().type == CssTokenType::kNumber) {
    stream.ConsumeIncludingWhitespace();
    has_indices = true;
  }
  const scoped_refptr<const CssVariableData> data =
      has_indices ? nullptr : EnvironmentVariable(name);
  return AppendDataWithFallback(data.get(), stream, resolver, out);
}

// -internal-auto-base(<value>, <value with base appearance>)
bool StyleCascade::ResolveAutoBaseInto(CssTokenStream& stream,
                                       CascadeResolver& resolver,
                                       CssTokenSequence& out) {
  const CssPropertyRef appearance(CssPropertyId::kAppearance);
  if (resolver.DetectCycle(appearance)) {
    return false;
  }
  LookupAndApply(appearance, resolver);
  if (HasBaseAppearance()) {
    stream.SkipUntilPeekedTypeIs<CssTokenType::kComma>();
    if (stream.AtEnd()) {
      // Only Chrome's own sheets are parsed with the function, so a page's
      // declaration can have any argument here.
      return false;
    }
    stream.ConsumeIncludingWhitespace();
  }
  return ResolveTokensInto(stream, resolver, CssTokenType::kComma, out);
}

bool StyleCascade::AppendDataWithFallback(const CssVariableData* data,
                                          CssTokenStream& stream,
                                          CascadeResolver& resolver,
                                          CssTokenSequence& out) {
  if (data) {
    return out.Append(*data);
  }
  if (stream.Peek().type != CssTokenType::kComma) {
    return false;
  }
  stream.Consume();
  stream.ConsumeWhitespace();
  CssTokenSequence fallback;
  return ResolveTokensInto(stream, resolver, CssTokenType::kEndOfFile,
                           fallback) &&
         out.AppendFallback(fallback);
}

const CssValue& StyleCascade::ValueAt(CascadePriority priority) const {
  return match_result_.GetMatchedProperties()[priority.RuleIndex()]
      .properties->Properties()[priority.DeclarationIndex()]
      .Value();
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

bool StyleCascade::HasBaseAppearance() const {
  const StyleResolverState::ElementContext& element = state_.element();
  if (element.SupportsBaseAppearance(state_.builder().Appearance())) {
    return true;
  }
  // What has no look of its own follows what it is a part of.
  return state_.builder().InBaseAppearance() &&
         (element.IsFileSelectorButton() ||
          !(element.SupportsBaseAppearance(AppearanceValue::kBase) ||
            element.SupportsBaseAppearance(AppearanceValue::kBaseSelect)));
}

}  // namespace mitto
