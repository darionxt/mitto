// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The rules of a style sheet, put where an element that they may be for finds
// them.
//
// A rule is kept once for each selector of its list, by the ID, the class, the
// attribute, the type or what else the end of the selector asks for, so that an
// element is matched only against the rules that have something of it there. It
// keeps the place that it has in the sheet, with the sheets that this one
// imports before it. The rules whose media query or @supports does not match
// are left out, and the layer that each rule is in is kept beside it.
//
// Blink's matches faster with Bloom filters of the ancestors and matchers of
// attribute values, which change nothing that a page can see.
//
// Upstream: third_party/blink/renderer/core/css/rule_set.h
// Upstream: third_party/blink/renderer/core/css/rule_set.cc
// Upstream: third_party/blink/renderer/core/css/valid_property_filter.h

#ifndef MITTO_STYLE_RULE_SET_H_
#define MITTO_STYLE_RULE_SET_H_

#include <stdint.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/style_rule.h"
#include "mitto/style/cascade_layer.h"
#include "mitto/style/rule_features.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace mitto {

class MediaQueryEvaluator;
class MediaQuerySet;
struct StyleSheetRules;

// Which properties count in a rule, by the pseudo-element that it is for.
enum class ValidPropertyFilter : uint8_t {
  // All of them.
  kNoFilter,
  // https://w3c.github.io/webvtt/#the-cue-pseudo-element
  kCue,
  // https://drafts.csswg.org/css-pseudo-4/#first-letter-styling
  kFirstLetter,
  // https://drafts.csswg.org/css-pseudo-4/#first-line-styling
  kFirstLine,
  // https://drafts.csswg.org/css-pseudo-4/#marker-pseudo
  kMarker,
  // https://drafts.csswg.org/css-pseudo-4/#highlight-styling
  kHighlight,
  // https://drafts.csswg.org/css-anchor-position-1/#fallback-rule
  kPositionTry,
  // https://drafts.csswg.org/css-page-3/#page-property-list
  kPageContext,
};

// An @scope rule, with the one around it, or null.
struct StyleScope {
  StyleScope(scoped_refptr<const StyleRuleScope> rule,
             const StyleScope* parent);
  ~StyleScope();

  const scoped_refptr<const StyleRuleScope> rule;
  const raw_ptr<const StyleScope> parent;
};

// An @container rule, with the one around it, or null.
struct StyleContainer {
  StyleContainer(scoped_refptr<const StyleRuleContainer> rule,
                 const StyleContainer* parent);
  ~StyleContainer();

  const scoped_refptr<const StyleRuleContainer> rule;
  const raw_ptr<const StyleContainer> parent;
};

// Where a rule of a rule set is, whose members the rule set owns.
struct RulePlace {
  // Each is null for none.
  raw_ptr<CascadeLayer> layer = nullptr;
  raw_ptr<const StyleScope> scope = nullptr;
  raw_ptr<const StyleContainer> container = nullptr;
  bool is_starting_style = false;
};

// A rule with one of the selectors of its list.
class RuleData {
 public:
  // A selector that begins after as many simple selectors of its list is left
  // out, and a rule after as many in the set.
  static constexpr size_t kMaxSelectorStart = (size_t{1} << 13) - 1;
  static constexpr size_t kMaxRules = size_t{1} << 18;

  // `position` is its number among the rules of the set.
  RuleData(scoped_refptr<const StyleRule> rule,
           size_t selector_index,
           uint32_t position,
           const RulePlace& place);
  RuleData(const RuleData&);
  RuleData& operator=(const RuleData&);
  RuleData(RuleData&&);
  RuleData& operator=(RuleData&&);
  ~RuleData();

  const StyleRule& Rule() const { return *rule_; }
  const CssComplexSelector& Selector() const {
    return rule_->Selectors()->complexes[selector_index_];
  }
  uint32_t Position() const { return position_; }
  uint32_t Specificity() const { return specificity_; }
  // The innermost of each that it is in, or null.
  const CascadeLayer* Layer() const { return place_.layer; }
  const StyleScope* Scope() const { return place_.scope; }
  const StyleContainer* Container() const { return place_.container; }
  ValidPropertyFilter PropertyFilter() const { return property_filter_; }
  // Whether it is in @starting-style.
  bool IsStartingStyle() const { return place_.is_starting_style; }

 private:
  scoped_refptr<const StyleRule> rule_;
  RulePlace place_;
  uint32_t selector_index_;
  uint32_t position_;
  uint32_t specificity_;
  ValidPropertyFilter property_filter_;
};

// A sheet with the sheets that its @import rules have brought.
struct StyleSheetWithImports {
  StyleSheetWithImports();
  explicit StyleSheetWithImports(const StyleSheetRules* rules);
  StyleSheetWithImports(StyleSheetWithImports&&);
  StyleSheetWithImports& operator=(StyleSheetWithImports&&);
  ~StyleSheetWithImports();

  // Null for an import that has brought none.
  raw_ptr<const StyleSheetRules> rules = nullptr;
  // One for each of its import rules in turn, or fewer.
  std::vector<StyleSheetWithImports> imports;
};

class RuleSet : public base::RefCounted<RuleSet> {
 public:
  // A rule that is for no element, with the layer that it is in, or null.
  template <typename Rule>
  struct Layered {
    scoped_refptr<const Rule> rule;
    raw_ptr<const CascadeLayer> layer;
  };

  RuleSet(const StyleSheetWithImports& sheet,
          const MediaQueryEvaluator& evaluator);
  RuleSet(const RuleSet&) = delete;
  RuleSet& operator=(const RuleSet&) = delete;

  // The rules whose end asks for this ID, class, attribute or type name. IDs
  // and classes are in lower case in quirks mode.
  base::span<const RuleData> IdRules(std::u16string_view id) const;
  base::span<const RuleData> ClassRules(std::u16string_view class_name) const;
  base::span<const RuleData> AttributeRules(std::u16string_view name) const;
  base::span<const RuleData> TagRules(std::u16string_view local_name) const;
  // Those of input[type=...], by the value in lower case, which are in none of
  // the above.
  base::span<const RuleData> InputRules(std::u16string_view type) const;
  // Those of the pseudo-element that an element in the user agent's shadow tree
  // is found by, its ShadowPseudoId().
  base::span<const RuleData> UaShadowPseudoElementRules(
      std::u16string_view shadow_pseudo_id) const;
  base::span<const RuleData> LinkPseudoClassRules() const {
    return link_pseudo_class_rules_;
  }
  base::span<const RuleData> CuePseudoRules() const {
    return cue_pseudo_rules_;
  }
  base::span<const RuleData> FocusPseudoClassRules() const {
    return focus_pseudo_class_rules_;
  }
  base::span<const RuleData> FocusVisiblePseudoClassRules() const {
    return focus_visible_pseudo_class_rules_;
  }
  base::span<const RuleData> ScrollbarRules() const { return scrollbar_rules_; }
  base::span<const RuleData> RootElementRules() const {
    return root_element_rules_;
  }
  base::span<const RuleData> ShadowHostRules() const {
    return shadow_host_rules_;
  }
  base::span<const RuleData> PartPseudoRules() const {
    return part_pseudo_rules_;
  }
  base::span<const RuleData> SlottedPseudoElementRules() const {
    return slotted_pseudo_element_rules_;
  }
  // The rest, which any element may match.
  base::span<const RuleData> UniversalRules() const { return universal_rules_; }
  // Whether one of them may match the host of the tree of the sheet.
  bool MustCheckUniversalRulesForShadowHost() const {
    return must_check_universal_rules_for_shadow_host_;
  }

  const std::vector<Layered<StyleRulePage>>& PageRules() const {
    return page_rules_;
  }
  const std::vector<Layered<StyleRuleFontFace>>& FontFaceRules() const {
    return font_face_rules_;
  }
  const std::vector<Layered<StyleRuleKeyframes>>& KeyframesRules() const {
    return keyframes_rules_;
  }
  const std::vector<Layered<StyleRuleProperty>>& PropertyRules() const {
    return property_rules_;
  }
  const std::vector<Layered<StyleRuleFunction>>& FunctionRules() const {
    return function_rules_;
  }
  const std::vector<Layered<StyleRuleCounterStyle>>& CounterStyleRules() const {
    return counter_style_rules_;
  }
  const std::vector<Layered<StyleRulePositionTry>>& PositionTryRules() const {
    return position_try_rules_;
  }

  // The root of its layers, or null if it has none.
  const CascadeLayer* CascadeLayers() const { return layers_.get(); }

  // Of this one alone.
  uint64_t Id() const { return id_; }
  // What its selectors ask about.
  const RuleFeatures& Features() const { return features_; }

  // Whether it has a rule in an @container.
  bool HasContainers() const { return !containers_.empty(); }

  // How many selectors its style rules have.
  uint32_t RuleCount() const { return rule_count_; }

  // Whether a media query of the sheet now has another result than when this
  // was made, and it must be made anew.
  bool DidMediaQueryResultsChange(const MediaQueryEvaluator& evaluator) const;

 private:
  friend class base::RefCounted<RuleSet>;

  using RuleMap = absl::flat_hash_map<std::u16string, std::vector<RuleData>>;

  struct MediaQueryResult {
    // What holds the queries.
    scoped_refptr<const StyleRuleBase> rule;
    raw_ptr<const MediaQuerySet> queries;
    bool matches;
  };

  ~RuleSet();

  void AddRulesFromSheet(const StyleSheetWithImports& sheet,
                         const MediaQueryEvaluator& evaluator,
                         CascadeLayer* layer);
  void AddChildRules(const StyleRuleList& rules,
                     const MediaQueryEvaluator& evaluator,
                     const RulePlace& place);
  void AddStyleRule(scoped_refptr<const StyleRule> rule,
                    const MediaQueryEvaluator& evaluator,
                    const RulePlace& place);
  void AddToBestBucket(RuleData data);
  CascadeLayer& GetOrAddSubLayer(CascadeLayer* layer, const CssLayerName& name);
  // MatchMediaForAddRules(): whether `queries`, which `rule` holds, match.
  bool MatchesMedia(scoped_refptr<const StyleRuleBase> rule,
                    const MediaQuerySet& queries,
                    const MediaQueryEvaluator& evaluator);

  // The rules below refer to them.
  std::unique_ptr<CascadeLayer> layers_;
  std::vector<std::unique_ptr<const StyleScope>> scopes_;
  std::vector<std::unique_ptr<const StyleContainer>> containers_;

  RuleMap id_rules_;
  RuleMap class_rules_;
  RuleMap attribute_rules_;
  RuleMap tag_rules_;
  RuleMap input_rules_;
  RuleMap ua_shadow_pseudo_element_rules_;
  std::vector<RuleData> link_pseudo_class_rules_;
  std::vector<RuleData> cue_pseudo_rules_;
  std::vector<RuleData> focus_pseudo_class_rules_;
  std::vector<RuleData> focus_visible_pseudo_class_rules_;
  std::vector<RuleData> scrollbar_rules_;
  std::vector<RuleData> root_element_rules_;
  std::vector<RuleData> shadow_host_rules_;
  std::vector<RuleData> part_pseudo_rules_;
  std::vector<RuleData> slotted_pseudo_element_rules_;
  std::vector<RuleData> universal_rules_;
  bool must_check_universal_rules_for_shadow_host_ = false;

  std::vector<Layered<StyleRulePage>> page_rules_;
  std::vector<Layered<StyleRuleFontFace>> font_face_rules_;
  std::vector<Layered<StyleRuleKeyframes>> keyframes_rules_;
  std::vector<Layered<StyleRuleProperty>> property_rules_;
  std::vector<Layered<StyleRuleFunction>> function_rules_;
  std::vector<Layered<StyleRuleCounterStyle>> counter_style_rules_;
  std::vector<Layered<StyleRulePositionTry>> position_try_rules_;

  const uint64_t id_;
  RuleFeatures features_;
  std::vector<MediaQueryResult> media_query_results_;
  uint32_t rule_count_ = 0;
};

}  // namespace mitto

#endif  // MITTO_STYLE_RULE_SET_H_
