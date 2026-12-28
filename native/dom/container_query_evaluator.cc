// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Media Query Evaluator
//
// Copyright (C) 2006 Kimmo Kinnunen <kimmo.t.kinnunen@nokia.com>.
// Copyright (C) 2013 Apple Inc. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/container_query_evaluator.cc
// Upstream: third_party/blink/renderer/core/css/container_selector.cc
// Upstream: third_party/blink/renderer/core/css/css_container_values.cc
// Upstream: third_party/blink/renderer/core/css/media_query_evaluator.cc
// Upstream: third_party/blink/renderer/core/css/style_recalc_context.cc
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.cc

#include "mitto/dom/container_query_evaluator.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/memory/values_equivalent.h"
#include "base/strings/strcat.h"
#include "mitto/css/container_query.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/out_of_flow_data.h"
#include "mitto/dom/scroll_state_query_snapshot.h"
#include "mitto/dom/style_engine.h"
#include "mitto/layout/container_state.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/font_size_style.h"
#include "mitto/style/rule_set.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_builder_layout_converter.h"
#include "mitto/style/style_font.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

namespace {

// A feature that style() tests.
bool IsStyleFeature(const MediaQueryExp& feature) {
  return feature.reference ||
         CssVariableParser::IsValidVariableName(feature.feature);
}

// What scroll-state() tests.
bool IsScrollStateFeature(std::u16string_view name) {
  return name == u"stuck" || name == u"snapped" || name == u"scrollable" ||
         name == u"scrolled";
}

// StuckMediaFeatureEval(), SnappedMediaFeatureEval(),
// ScrollableMediaFeatureEval() and ScrolledMediaFeatureEval(), for a container
// that writes in `writing_direction`.
KleeneValue EvaluateScrollStateFeature(const MediaQueryExp& feature,
                                       const ContainerState& state,
                                       WritingDirectionMode writing_direction) {
  const auto kleene = [](bool is_true) {
    return is_true ? KleeneValue::kTrue : KleeneValue::kFalse;
  };
  const ContainerEdges& edges = feature.feature == u"stuck"     ? state.stuck
                                : feature.feature == u"snapped" ? state.snapped
                                : feature.feature == u"scrollable"
                                    ? state.scrollable
                                    : state.scrolled;
  const MediaQueryExpValue& value = feature.bounds.right.value;
  if (!value.IsValid()) {
    return kleene(!edges.IsNone());
  }
  if (!value.IsId()) {
    return KleeneValue::kFalse;
  }
  const std::u16string_view id = value.Id();
  if (id == u"none") {
    return kleene(edges.IsNone());
  }
  if (id == u"both") {
    return kleene(edges.horizontal && edges.vertical);
  }

  const auto to_logical = [](unsigned physical, bool is_flipped) {
    return is_flipped && physical != kContainerEdgeNone &&
                   physical != kContainerEdgeBoth
               ? physical ^ kContainerEdgeBoth
               : physical;
  };
  const bool is_horizontal = writing_direction.IsHorizontal();
  const unsigned inline_edges =
      to_logical(is_horizontal ? edges.horizontal : edges.vertical,
                 writing_direction.IsRtl());
  const unsigned block_edges =
      to_logical(is_horizontal ? edges.vertical : edges.horizontal,
                 writing_direction.IsFlippedBlocks());
  struct Answer {
    std::u16string_view id;
    unsigned edges;
  };
  const Answer answers[] = {
      {u"top", edges.vertical & kContainerEdgeStart},
      {u"left", edges.horizontal & kContainerEdgeStart},
      {u"bottom", edges.vertical & kContainerEdgeEnd},
      {u"right", edges.horizontal & kContainerEdgeEnd},
      {u"block-start", block_edges & kContainerEdgeStart},
      {u"block-end", block_edges & kContainerEdgeEnd},
      {u"inline-start", inline_edges & kContainerEdgeStart},
      {u"inline-end", inline_edges & kContainerEdgeEnd},
      {u"x", edges.horizontal},
      {u"y", edges.vertical},
      {u"block", block_edges},
      {u"inline", inline_edges},
  };
  return kleene(std::ranges::any_of(answers, [id](const Answer& answer) {
    return answer.id == id && answer.edges != kContainerEdgeNone;
  }));
}

// What anchored() tests.
bool IsAnchoredFeature(std::u16string_view name) {
  return name == u"fallback";
}

// FallbackMediaFeatureEval(), for a container with that style. `data` is null
// for one that layout has not taken out of the flow.
KleeneValue EvaluateAnchoredFeature(const MediaQueryExp& feature,
                                    const OutOfFlowData* data,
                                    const ComputedStyle& style) {
  const auto kleene = [](bool is_true) {
    return is_true ? KleeneValue::kTrue : KleeneValue::kFalse;
  };
  const OutOfFlowData::AnchoredFallback* const anchored =
      data ? data->GetAnchoredFallback() : nullptr;
  const MediaQueryExpValue& value = feature.bounds.right.value;
  if (!value.IsValid()) {
    return kleene(anchored);
  }
  if (value.IsId()) {
    return kleene(!anchored && value.Id() == u"none");
  }
  if (!anchored || !value.IsCssValue()) {
    return KleeneValue::kFalse;
  }
  // ToPhysicalFallback().
  const auto physical = [&](PositionTryFallback fallback) {
    fallback.position_area = fallback.position_area.ToPhysical(
        anchored->container_writing_direction, style.GetWritingDirection());
    return fallback;
  };
  return kleene(
      physical(anchored->fallback)
          .Matches(physical(style_builder_converter::ConvertPositionTryFallback(
              value.GetCssValue(), StyleTreeId(),
              /*allow_any_keyword=*/true))));
}

// ContainerSelector: what a query asks of the element that it is about.
class ContainerSelector {
  STACK_ALLOCATED();

 public:
  explicit ContainerSelector(const ContainerQuery& query)
      : name_(query.Name()) {
    if (query.Condition()) {
      FeatureCollector collector(*this);
      query.Condition()->Evaluate(collector);
    }
  }

  bool Matches(const ComputedStyle& style) const {
    if (!name_.empty() &&
        !std::ranges::contains(style.ContainerName(), name_)) {
      return false;
    }
    unsigned type = type_;
    const bool is_horizontal = style.IsHorizontalWritingMode();
    if (is_horizontal ? has_width_ : has_height_) {
      type |= kContainerTypeInlineSize;
    }
    if (is_horizontal ? has_height_ : has_width_) {
      type |= kContainerTypeBlockSize;
    }
    return (style.ContainerType() & type) == type;
  }

  bool SelectsSizeContainers() const {
    return has_width_ || has_height_ || (type_ & kContainerTypeSize);
  }

  // SelectsSnapContainers(), and SelectsStickyContainers(),
  // SelectsScrollableContainers() and SelectsScrolledContainers() in one.
  bool AsksForSnapped() const { return has_snapped_; }
  bool AsksForStuckOrScroll() const { return has_stuck_or_scroll_; }
  // SelectsStyleContainers().
  bool AsksForStyle() const { return has_style_; }

  // Whether it asks for nothing else than a size.
  bool SelectsSizeContainersAlone() const {
    return SelectsSizeContainers() && !has_style_ &&
           !(type_ & (kContainerTypeScrollState | kContainerTypeAnchored));
  }

 private:
  class FeatureCollector final : public ConditionalExpNodeVisitor {
    STACK_ALLOCATED();

   public:
    explicit FeatureCollector(ContainerSelector& selector)
        : selector_(selector) {}

    KleeneValue EvaluateFeature(const MediaQueryExp& feature) override {
      if (IsStyleFeature(feature)) {
        selector_.has_style_ = true;
      } else {
        selector_.AddFeature(feature.feature);
      }
      return KleeneValue::kUnknown;
    }

   private:
    ContainerSelector& selector_;
  };

  void AddFeature(std::u16string_view name) {
    const auto is_size = [&](std::u16string_view size) {
      return name == size || name == base::StrCat({u"min-", size}) ||
             name == base::StrCat({u"max-", size});
    };
    if (IsScrollStateFeature(name)) {
      type_ |= kContainerTypeScrollState;
      (name == u"snapped" ? has_snapped_ : has_stuck_or_scroll_) = true;
    } else if (IsAnchoredFeature(name)) {
      type_ |= kContainerTypeAnchored;
    } else if (is_size(u"inline-size")) {
      type_ |= kContainerTypeInlineSize;
    } else if (is_size(u"block-size")) {
      type_ |= kContainerTypeBlockSize;
    } else if (is_size(u"width")) {
      has_width_ = true;
    } else if (is_size(u"height")) {
      has_height_ = true;
    } else if (is_size(u"aspect-ratio") || name == u"orientation") {
      has_width_ = true;
      has_height_ = true;
    }
  }

  const std::u16string& name_;
  // Those of EContainerType that it needs in any writing mode.
  unsigned type_ = kContainerTypeNormal;
  bool has_width_ = false;
  bool has_height_ = false;
  bool has_style_ = false;
  bool has_snapped_ = false;
  bool has_stuck_or_scroll_ = false;
};

// Whether the box of the pseudo-element stands beside that of the element and
// not in it, so that no size of the element's tells it anything.
bool IsLayoutSiblingOfOriginatingElement(const Element& element,
                                         PseudoId pseudo_id) {
  if (&element == element.GetDocument().DocumentElement()) {
    return pseudo_id == kPseudoIdSkeleton;
  }
  switch (pseudo_id) {
    case kPseudoIdScrollButtonBlockStart:
    case kPseudoIdScrollButtonInlineStart:
    case kPseudoIdScrollButtonBlockEnd:
    case kPseudoIdScrollButtonInlineEnd:
    case kPseudoIdScrollButton:
    case kPseudoIdScrollMarkerGroup:
    case kPseudoIdScrollMarkerGroupAfter:
    case kPseudoIdScrollMarkerGroupBefore:
    case kPseudoIdInterestButton:
      return true;
    default:
      return false;
  }
}

// Whether `flags` are of a result that Blink keeps although the glyphs of the
// container's font count for it.
bool KeepsResultOfGlyphs(CssToLengthConversionData::Flags flags) {
  using enum CssToLengthConversionData::Flag;
  return (flags & kGlyphRelative) &&
         !(flags & (kRootFontRelative | kViewport | kSmallLargeViewport |
                    kDynamicViewport | kContainerRelative | kSiblingRelative));
}

// Notes in `size` what `result`, one of its results, goes by: `flags` are those
// of the query that `selector` is of, and `style` is the container's.
void SetDependencies(CssToLengthConversionData::Flags flags,
                     const ContainerSelector& selector,
                     const ComputedStyle& style,
                     ContainerSize::Result& result,
                     ContainerSize& size) {
  result.glyph_style =
      selector.SelectsSizeContainersAlone() && KeepsResultOfGlyphs(flags)
          ? base::WrapRefCounted(&style)
          : nullptr;
  size.uses_line_height |= !!(flags & CssToLengthConversionData::kLhRelative);
}

// ApplyScrollStateAndStyleChanges(): whether `result`, one of those of `size`,
// holds for the container with the style that it has now, if it has the size
// that it had.
bool IsCurrent(const ContainerSize::Result& result,
               const ContainerSize& size,
               const ComputedStyle& style) {
  if (!result.glyph_style || style.IsEnsuredInDisplayNone() ||
      style.Display() == EDisplay::kContents) {
    return false;
  }
  const ComputedStyle& old_style = *result.glyph_style;
  return style.ContainerType() == old_style.ContainerType() &&
         style.GetWritingDirection() == old_style.GetWritingDirection() &&
         base::ValuesEquivalent(style.GetFont(), old_style.GetFont()) &&
         (!size.uses_line_height ||
          style.GetFontSizeStyle().ComputedLineHeight() ==
              old_style.GetFontSizeStyle().ComputedLineHeight());
}

}  // namespace

ContainerSize::ContainerSize() = default;

ContainerSize::~ContainerSize() = default;

void ContainerSize::ClearResults() {
  results.clear();
  uses_line_height = false;
  is_referenced_by_unit = false;
  is_outdated = false;
}

ContainerQueryEvaluator::ContainerQueryEvaluator(Element& element,
                                                 PseudoId pseudo_id,
                                                 StyleEngine& engine)
    : start_(pseudo_id != kPseudoIdNone ? &element
                                        : element.FlatTreeParentElement()),
      size_start_(IsLayoutSiblingOfOriginatingElement(element, pseudo_id)
                      ? start_->FlatTreeParentElement()
                      : start_),
      engine_(engine) {}

ContainerQueryEvaluator::~ContainerQueryEvaluator() = default;

// static
bool ContainerQueryEvaluator::UpdateResults(Element& container,
                                            StyleEngine& engine) {
  ContainerQueryEvaluator evaluator(container, kPseudoIdNone, engine);
  ContainerSize& size = container.EnsureContainerSize();
  for (auto& [query, result] : size.results) {
    CssToLengthConversionData::Flags flags = 0;
    if (evaluator.Matches(*query->Condition(), container, flags) !=
        result.matches) {
      return true;
    }
    // Without a size the query did not come to its lengths.
    SetDependencies(flags, ContainerSelector(*query),
                    evaluator.StyleOf(container), result, size);
  }
  return false;
}

// static
bool ContainerQueryEvaluator::HasOtherScrollStateResults(Element& container,
                                                         StyleEngine& engine) {
  const ScrollStateQuerySnapshot::Results& results =
      container.GetScrollStateQuerySnapshot()->GetResults();
  if (results.empty()) {
    return false;
  }
  ContainerQueryEvaluator evaluator(container, kPseudoIdNone, engine);
  // Hidden content has no style until someone asks for one.
  return !container.ComputedStyleOf(engine.Version()) ||
         std::ranges::any_of(results, [&](const auto& entry) {
           CssToLengthConversionData::Flags flags = 0;
           return evaluator.Matches(*entry.first->Condition(), container,
                                    flags) != entry.second.matches;
         });
}

bool ContainerQueryEvaluator::Matches(const StyleContainer& container) {
  const auto found = cache_.find(&container);
  if (found != cache_.end()) {
    return found->second;
  }
  const bool matches = (!container.parent || Matches(*container.parent)) &&
                       Matches(container.rule->ContainerQueries());
  cache_.emplace(&container, matches);
  return matches;
}

bool ContainerQueryEvaluator::Matches(const ContainerQuerySet& queries) {
  return std::ranges::any_of(queries.Queries(),
                             [&](const std::unique_ptr<ContainerQuery>& query) {
                               return Matches(*query, queries);
                             });
}

bool ContainerQueryEvaluator::Matches(const ContainerQuery& query,
                                      const ContainerQuerySet& queries) {
  engine_.DidAskForContainers();
  const ConditionalExpNode* const condition = query.Condition();
  if (condition && condition->ContainsUnknown()) {
    return false;
  }
  const ContainerSelector selector(query);
  if (selector.SelectsSizeContainers()) {
    engine_.SetHadLayoutUpgradeInBlink();
  }
  Element* container = selector.SelectsSizeContainers() ? size_start_ : start_;
  while (container && !selector.Matches(StyleOf(*container))) {
    container = container->FlatTreeParentElement();
  }
  if (container && (!condition || selector.AsksForStyle())) {
    container->SetIsStyleContainer();
  }
  if (!container || !condition) {
    return container != nullptr;
  }
  ScrollStateQuerySnapshot* scroll_state = nullptr;
  if (selector.AsksForSnapped() || selector.AsksForStuckOrScroll()) {
    engine_.DidAskForScrollState();
    if (StyleOf(*container).IsEnsuredInDisplayNone()) {
      ScrollStateQuerySnapshot::ForgetStateOf(*container);
    }
    scroll_state = &container->EnsureScrollStateQuerySnapshot();
    if (selector.AsksForSnapped()) {
      scroll_state->SetDependsOnSnapped();
    }
    if (selector.AsksForStuckOrScroll()) {
      scroll_state->SetDependsOnBox();
    }
  }
  CssToLengthConversionData::Flags flags = 0;
  const auto evaluate = [&] {
    const bool matches = Matches(*condition, *container, flags);
    if (scroll_state) {
      scroll_state->AddResult(query, queries, matches);
    }
    return matches;
  };
  if (!selector.SelectsSizeContainers()) {
    return evaluate();
  }
  // EvalAndAdd(): only another size or style of the container has its queries
  // evaluated again, not another font face for the same style.
  ContainerSize& size = SizeForStyles(*container);
  const auto known = size.results.find(&query);
  if (!scroll_state && known != size.results.end() && !size.is_outdated &&
      IsCurrent(known->second, size, StyleOf(*container))) {
    engine_.SetStyleAffectedByLayout();
    return known->second.matches;
  }
  const bool matches = evaluate();
  ContainerSize::Result result{.queries = base::WrapRefCounted(&queries),
                               .matches = matches};
  SetDependencies(flags, selector, StyleOf(*container), result, size);
  size.results.insert_or_assign(&query, std::move(result));
  return matches;
}

bool ContainerQueryEvaluator::Matches(const ConditionalExpNode& condition,
                                      Element& container,
                                      CssToLengthConversionData::Flags& flags) {
  class Visitor final : public ConditionalExpNodeVisitor {
    STACK_ALLOCATED();

   public:
    Visitor(ContainerQueryEvaluator& evaluator,
            Element& container,
            CssToLengthConversionData::Flags& flags)
        : evaluator_(evaluator), container_(container), flags_(flags) {}

    KleeneValue EvaluateFeature(const MediaQueryExp& feature) override {
      return evaluator_.EvaluateFeature(feature, container_, flags_);
    }

   private:
    ContainerQueryEvaluator& evaluator_;
    Element& container_;
    CssToLengthConversionData::Flags& flags_;
  };
  Visitor visitor(*this, container, flags);
  return condition.Evaluate(visitor) == KleeneValue::kTrue;
}

const ComputedStyle& ContainerQueryEvaluator::StyleOf(
    const Element& container) {
  return *container.ComputedStyleOf(engine_.Version());
}

KleeneValue ContainerQueryEvaluator::EvaluateFeature(
    const MediaQueryExp& feature,
    Element& container,
    CssToLengthConversionData::Flags& flags) {
  if (IsStyleFeature(feature)) {
    return engine_.EvaluateContainerStyleFeature(container, feature);
  }
  if (IsAnchoredFeature(feature.feature)) {
    return EvaluateAnchoredFeature(feature, container.GetOutOfFlowData(),
                                   StyleOf(container));
  }
  if (IsScrollStateFeature(feature.feature)) {
    return EvaluateScrollStateFeature(
        feature, container.EnsureScrollStateQuerySnapshot().State(),
        StyleOf(container).GetWritingDirection());
  }
  return engine_.EvaluateContainerSizeFeature(
      container, feature, SizeOf(container, StyleOf(container)), flags);
}

ContainerSizeValues ContainerQueryEvaluator::SizeOf(
    Element& container,
    const ComputedStyle& style) {
  engine_.SetStyleAffectedByLayout();
  const ContainerSize& size = container.EnsureContainerSize();
  ContainerSizeValues values;
  values.is_horizontal = style.IsHorizontalWritingMode();
  values.strict_mode = !engine_.GetDocument().InQuirksMode();
  if (style.IsEnsuredInDisplayNone() ||
      style.Display() == EDisplay::kContents) {
    // The size may be from before `content-visibility` hid the container, whose
    // new styles no box tree hears of.
    return values;
  }
  // An axis counts only where `container-type` names it and the box is
  // contained along it, which a layout tells.
  LogicalAxes type = kLogicalAxesNone;
  if (style.ContainerType() & kContainerTypeInlineSize) {
    type |= kLogicalAxesInline;
  }
  if (style.ContainerType() & kContainerTypeBlockSize) {
    type |= kLogicalAxesBlock;
  }
  const PhysicalAxes axes =
      ToPhysicalAxes(type, style.GetWritingMode()) & size.contained_axes;
  if ((axes & kPhysicalAxesHorizontal) != kPhysicalAxesNone) {
    values.width = size.size.width.ToDouble();
  }
  if ((axes & kPhysicalAxesVertical) != kPhysicalAxesNone) {
    values.height = size.size.height.ToDouble();
  }
  return values;
}

ContainerSize& ContainerQueryEvaluator::SizeForStyles(Element& container) {
  ContainerSize& size = container.EnsureContainerSize();
  if (size.valid_from != engine_.ValidFrom()) {
    size.valid_from = engine_.ValidFrom();
    // All styles are made again since then, so what older ones asked for no
    // longer counts, such as the queries of a sheet that is gone.
    size.results.clear();
    size.uses_line_height = false;
    size.is_referenced_by_unit = false;
  }
  return size;
}

std::optional<double> ContainerQueryEvaluator::FindSize(PhysicalAxes axis) {
  engine_.DidAskForContainers();
  const bool is_width = axis == kPhysicalAxesHorizontal;
  for (Element* container = size_start_; container;
       container = container->FlatTreeParentElement()) {
    const ComputedStyle& style = StyleOf(*container);
    const unsigned type = is_width == style.IsHorizontalWritingMode()
                              ? kContainerTypeInlineSize
                              : kContainerTypeBlockSize;
    if ((style.ContainerType() & type) != type) {
      continue;
    }
    SizeForStyles(*container).is_referenced_by_unit = true;
    const ContainerSizeValues size = SizeOf(*container, style);
    if (const std::optional<double>& length =
            is_width ? size.width : size.height) {
      return length;
    }
  }
  return std::nullopt;
}

}  // namespace mitto
