// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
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
// Copyright (c) 2008, 2009, Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT{
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,{
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.cc
// Upstream: third_party/blink/renderer/core/css/resolver/element_resolve_context.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/scroll/scrollbar_theme_aura.cc
// Upstream: ui/native_theme/native_theme_fluent.h

#include "mitto/dom/style_resolver.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/adapters.h"
#include "base/memory/stack_allocated.h"
#include "base/no_destructor.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_random_key.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_rule_collector.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/part_names.h"
#include "mitto/dom/presentational_hints.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/selector_checker.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/style_adjuster.h"
#include "mitto/dom/style_engine.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/default_style_sheets.h"
#include "mitto/style/match_result.h"
#include "mitto/style/rule_set.h"
#include "mitto/style/style_cascade.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

// Chrome's scrollbars on Windows, in CSS pixels, which take room from what
// they are in: NativeThemeFluent::kScrollbarThickness, and kThinProportion of
// it for `scrollbar-width: thin`.
constexpr StyleResolverState::ScrollbarThickness kScrollbarThickness{
    .normal = 15,
    .thin = 10,
};

// What a value asks of the element whose style it is for.
class ElementContext final : public StyleResolverState::ElementContext {
  STACK_ALLOCATED();

 public:
  ElementContext(Element& element, StyleEngine& engine)
      : element_(element), engine_(engine) {}

  // No box says how large a container is yet.
  std::optional<double> ContainerWidth() const override { return std::nullopt; }
  std::optional<double> ContainerHeight() const override {
    return std::nullopt;
  }

  double SiblingIndex() const override {
    double index = 1;
    for (const Node* node = element_.PreviousSibling(); node;
         node = node->PreviousSibling()) {
      index += node->IsElementNode();
    }
    return index;
  }
  double SiblingCount() const override {
    double count = SiblingIndex();
    for (const Node* node = element_.NextSibling(); node;
         node = node->NextSibling()) {
      count += node->IsElementNode();
    }
    return count;
  }
  double RandomBaseValue(const CssRandomKey& key) const override {
    return engine_.RandomBaseValue(key, element_);
  }

  // Element::SupportsBaseAppearance(): Chrome gives the base look to a select
  // alone, and not to one that takes several options in its popup.
  bool SupportsBaseAppearance(AppearanceValue appearance) const override {
    if (appearance != AppearanceValue::kBaseSelect ||
        !element_.HasHTMLTagName(u"select")) {
      return false;
    }
    const auto& select = static_cast<const HTMLSelectElement&>(element_);
    return !select.UsesMenuList() || !select.IsMultiple();
  }
  // It is in the user agent's shadow tree of a file input, which a Page does
  // not make.
  bool IsFileSelectorButton() const override { return false; }

 private:
  Element& element_;
  StyleEngine& engine_;
};

scoped_refptr<const CssPropertyValueSet> DeclarationsOf(
    CssPropertyId property,
    scoped_refptr<const CssValue> value) {
  return base::MakeRefCounted<CssPropertyValueSet>(
      std::vector<CssPropertyValue>{
          CssPropertyValue(CssPropertyName(property), std::move(value))},
      CssParserMode::kHtmlStandardMode);
}

// DocumentElementUserAgentDeclarations(): the color that the root element has
// before any rule goes by its color scheme.
const scoped_refptr<const CssPropertyValueSet>& RootDeclarations() {
  static const base::NoDestructor<scoped_refptr<const CssPropertyValueSet>>
      declarations(DeclarationsOf(
          CssPropertyId::kColor,
          base::MakeRefCounted<CssWideKeywordValue>(CssValueId::kInitial)));
  return *declarations;
}

// The direction of an element that takes it from its text.
const scoped_refptr<const CssPropertyValueSet>& LeftToRightDeclaration() {
  static const base::NoDestructor<scoped_refptr<const CssPropertyValueSet>>
      declaration(DeclarationsOf(
          CssPropertyId::kDirection,
          base::MakeRefCounted<CssIdentifierValue>(CssValueId::kLtr)));
  return *declaration;
}

const scoped_refptr<const CssPropertyValueSet>& RightToLeftDeclaration() {
  static const base::NoDestructor<scoped_refptr<const CssPropertyValueSet>>
      declaration(DeclarationsOf(
          CssPropertyId::kDirection,
          base::MakeRefCounted<CssIdentifierValue>(CssValueId::kRtl)));
  return *declaration;
}

// StyleResolver::ForEachUARulesForElement(). A Page has no fullscreen element
// and no view of a page's source.
std::vector<scoped_refptr<const RuleSet>> UserAgentRules(const Element& element,
                                                         StyleEngine& engine) {
  DefaultStyleSheets& sheets = engine.GetDefaultStyleSheets();
  const Document& document = engine.GetDocument();
  std::vector<scoped_refptr<const RuleSet>> rules;
  const std::optional<std::u16string>& namespace_uri =
      element.TagQName().namespace_uri;
  if (element.IsHTMLElement()) {
    rules.push_back(sheets.Rules(DefaultStyleSheet::kHtml));
    if (element.HasHTMLTagName(u"geolocation") ||
        element.HasHTMLTagName(u"usermedia")) {
      rules.push_back(sheets.Rules(DefaultStyleSheet::kCapabilityElement));
    }
  } else if (namespace_uri == html_names::kSvgNamespace) {
    rules.push_back(sheets.Rules(DefaultStyleSheet::kSvg));
  } else if (namespace_uri == html_names::kMathMlNamespace) {
    rules.push_back(sheets.Rules(DefaultStyleSheet::kMathMl));
  }
  if (document.InQuirksMode()) {
    rules.push_back(sheets.Rules(DefaultStyleSheet::kQuirks));
  }
  if (document.IsJsonDocument()) {
    rules.push_back(sheets.Rules(DefaultStyleSheet::kJsonDocument));
  }
  return rules;
}

// Finds the rules for one element.
class RuleMatcher {
  STACK_ALLOCATED();

 public:
  RuleMatcher(Element& element, StyleEngine& engine, MatchResult& result)
      : element_(element),
        engine_(engine),
        target_{.element = &element},
        result_(result),
        // Rules in @starting-style only say what a transition starts from.
        collector_(target_,
                   ElementRuleCollector::StartingStyle::kIgnored,
                   result) {}

  // StyleResolver::MatchAllRules().
  void MatchAllRules() {
    if (&element_ == engine_.GetDocument().DocumentElement()) {
      result_.AddMatchedProperties({.properties = RootDeclarations(),
                                    .origin = CascadeOrigin::kUserAgent});
    }
    const std::vector<scoped_refptr<const RuleSet>> user_agent_rules =
        UserAgentRules(element_, engine_);
    collector_.CollectMatchingRules({.rule_sets = user_agent_rules});
    collector_.SortAndTransferMatchedRules(CascadeOrigin::kUserAgent);

    MatchPresentationalHints();

    // MatchAuthorRules().
    MatchHostRules();
    MatchSlottedRules();
    std::optional<PartNames> part_names;
    if (const std::u16string* const part = element_.FindAttribute(u"part");
        part && element_.IsInShadowTree()) {
      part_names.emplace(*part);
      if (part_names->empty()) {
        part_names.reset();
      }
    }
    MatchElementScopeRules(part_names ? &*part_names : nullptr);
    if (part_names) {
      MatchOuterScopeRules(*part_names);
    }
  }

 private:
  // StyleResolver::MatchPresentationalHints().
  void MatchPresentationalHints() {
    constexpr CascadeOrigin kOrigin = CascadeOrigin::kAuthorPresentationalHint;
    collector_.AddElementStyleProperties(PresentationAttributeStyle(element_),
                                         kOrigin);
    collector_.AddElementStyleProperties(
        AdditionalPresentationAttributeStyle(element_), kOrigin);
    if (HasDirectionAuto(element_)) {
      collector_.AddElementStyleProperties(
          pseudo_class_state::IsRightToLeft(element_)
              ? RightToLeftDeclaration()
              : LeftToRightDeclaration(),
          kOrigin);
    }
  }

  // The rules with :host in the element's own shadow tree.
  void MatchHostRules() {
    ShadowRoot* const shadow_root = element_.GetShadowRoot();
    if (!shadow_root) {
      return;
    }
    result_.BeginAddingAuthorRulesForTreeScope(*shadow_root);
    collector_.CollectMatchingShadowHostRules(engine_.RulesOf(*shadow_root));
    collector_.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
  }

  // The rules with ::slotted() in the tree of the slot that takes the element,
  // of the slot that takes that slot, and so on, the last of them first.
  void MatchSlottedRules() {
    std::vector<HTMLSlotElement*> slots;
    for (HTMLSlotElement* slot = slot_assignment::FindSlot(element_); slot;
         slot = slot_assignment::FindSlot(*slot)) {
      slots.push_back(slot);
    }
    for (HTMLSlotElement* const slot : base::Reversed(slots)) {
      Node& tree_root = slot->TreeRoot();
      result_.BeginAddingAuthorRulesForTreeScope(tree_root);
      collector_.CollectMatchingSlottedRules(engine_.RulesOf(tree_root));
      collector_.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
    }
  }

  // The rules of the element's own tree, those with :host::part() too, and its
  // style attribute.
  void MatchElementScopeRules(const PartNames* part_names) {
    Node& tree_root = element_.TreeRoot();
    const MatchRequest request = engine_.RulesOf(tree_root);
    result_.BeginAddingAuthorRulesForTreeScope(tree_root);
    collector_.CollectMatchingRules(request);
    if (part_names) {
      collector_.CollectMatchingPartPseudoRules(request, *part_names);
    }
    collector_.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
    collector_.AddElementStyleProperties(element_.InlineStyle(),
                                         CascadeOrigin::kAuthor,
                                         /*is_inline_style=*/true);
  }

  // The rules with ::part() in the trees around the element's, as far as the
  // hosts export its names.
  void MatchOuterScopeRules(PartNames& part_names) {
    for (const Element* host = element_.OwnerShadowHost(); host;
         host = host->OwnerShadowHost()) {
      Node& tree_root = host->TreeRoot();
      result_.BeginAddingAuthorRulesForTreeScope(tree_root);
      collector_.CollectMatchingPartPseudoRules(engine_.RulesOf(tree_root),
                                                part_names);
      collector_.SortAndTransferMatchedRules(CascadeOrigin::kAuthor);
      const std::u16string* const exported =
          host->FindAttribute(u"exportparts");
      if (!exported) {
        return;
      }
      part_names.ExportThrough(*exported);
      if (part_names.empty()) {
        return;
      }
    }
  }

  Element& element_;
  StyleEngine& engine_;
  const StyleTarget target_;
  MatchResult& result_;
  ElementRuleCollector collector_;
};

// IsAtShadowBoundary().
ComputedStyleBuilder::ShadowBoundary ShadowBoundaryOf(const Element& element) {
  const Node* const parent = element.ParentNode();
  return parent && parent->IsShadowRoot()
             ? ComputedStyleBuilder::ShadowBoundary::kCrossed
             : ComputedStyleBuilder::ShadowBoundary::kNone;
}

// Element::ShouldStoreComputedStyle(): whether the element has a box, or what
// is in it can have one.
bool HasBoxOrContents(const Element& element, EDisplay display) {
  if (display != EDisplay::kNone) {
    return true;
  }
  return element.HasHTMLTagName(u"area") || element.HasHTMLTagName(u"frame") ||
         element.HasHTMLTagName(u"frameset");
}

}  // namespace

scoped_refptr<const ComputedStyle> ResolveStyle(Element& element,
                                                const StyleParents& parents,
                                                bool is_in_display_none,
                                                StyleEngine& engine) {
  MatchResult match_result;
  RuleMatcher(element, engine, match_result).MatchAllRules();

  const Document& document = engine.GetDocument();
  const ElementContext context(element, engine);
  // LayoutView::SubtractUnconditionalScrollbarsFromViewportUnits(): the root's
  // scrollbars narrow the viewport of all others.
  CssToLengthConversionData::ViewportSize viewport_size = engine.ViewportSize();
  if (parents.root) {
    viewport_size.Subtract(parents.root->UnconditionalScrollbarSize());
  }
  StyleResolverState state({
      .features = engine.features(),
      .font_cache = engine.GetFontCache(),
      .element = context,
      .initial_style = engine.InitialStyle(),
      .parent_style = parents.parent,
      .layout_parent_style = parents.layout_parent,
      .root_style = parents.root,
      .viewport_size = viewport_size,
      .scrollbar_thickness = kScrollbarThickness,
      .shadow_boundary = ShadowBoundaryOf(element),
      .is_root_element = &element == document.DocumentElement(),
      .quirks_mode = document.InQuirksMode(),
      .prefers_dark = engine.PrefersDark(),
      .system_theme = engine.GetSystemTheme(),
      .page_color_schemes = engine.PageColorSchemes(),
      .text_link_colors = engine.GetDocument().GetTextLinkColors(),
  });
  ComputedStyleBuilder& builder = state.builder();
  const bool is_link = pseudo_class_state::IsLink(element);
  if (is_link) {
    builder.SetIsLink();
  }
  StyleCascade(match_result, state).Apply();
  builder.SetIsOriginalDisplayInlineType(builder.IsDisplayInlineType());
  AdjustComputedStyle(element, state);

  builder.SetPseudoElementStyles(match_result.PseudoElementStyles().bits());
  // A Page keeps no history of visited links.
  builder.SetInsideLink(is_link ? EInsideLink::kInsideUnvisitedLink
                                : parents.parent.InsideLink());
  if (is_in_display_none || !HasBoxOrContents(element, builder.Display())) {
    builder.SetIsEnsuredInDisplayNone();
  }
  if (element.HasHTMLTagName(u"body")) {
    engine.GetDocument().GetTextLinkColors().text = builder.GetCurrentColor();
  }
  return builder.BuildStyle();
}

}  // namespace mitto
