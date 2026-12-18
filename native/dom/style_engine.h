// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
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
// What the styles of a document's elements go by besides the elements: its
// style sheets, its media, its fonts and the style that it has before any
// rule. It also says when they are out of date.
//
// A change of the tree, an attribute, a state or a sheet only raises a number.
// The next read of a style brings the styles of the element and its ancestors
// up to date, and no others, unlike Blink, which marks what each change can
// reach and updates it all before a frame. So a page that reads no style costs
// nothing here, and a change between two reads costs the ancestors' styles.
//
// Upstream: third_party/blink/renderer/core/css/style_engine.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.h

#ifndef MITTO_DOM_STYLE_ENGINE_H_
#define MITTO_DOM_STYLE_ENGINE_H_

#include <stdint.h>

#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_values.h"
#include "mitto/dom/element_rule_collector.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/style/color_scheme_flags.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/default_style_sheets.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/system_colors.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace fonts {
class FontCache;
}

class BoxTree;
class Color;
class CssRandomKey;
class Document;
class Element;
class Node;
struct PageStart;
struct StyleParents;

// The base values of random(), by the names of their keys.
using RandomBaseValues = std::map<std::u16string, double>;

class StyleEngine final : public cppgc::GarbageCollected<StyleEngine> {
 public:
  // `start` is the Page's, and `media` what media queries of the document see.
  StyleEngine(Document& document,
              const PageStart& start,
              const MediaValues& media);
  StyleEngine(const StyleEngine&) = delete;
  StyleEngine& operator=(const StyleEngine&) = delete;
  ~StyleEngine();

  void Trace(cppgc::Visitor* visitor) const;

  // Element::EnsureComputedStyle(): the element's style as it is now, with a
  // box or without, or null where no flat tree of the document has it.
  const ComputedStyle* EnsureComputedStyle(Element& element);
  // The same for a pseudo-element of it, whether it is there or not: a
  // highlight such as ::selection, or what is generated, such as ::before.
  // `argument` is the name in its parentheses. Null also for what no element
  // can have.
  const ComputedStyle* EnsurePseudoElementStyle(Element& element,
                                                PseudoId pseudo_id,
                                                std::u16string_view argument);
  // The styles of all elements that have a box, or could have one. `box_tree`
  // hears of each, parents first, or is null where nobody needs the boxes.
  void UpdateStyles(BoxTree* box_tree = nullptr);
  // RecalcStyleForSizeContainer(): the same for all in `container`, whose size
  // is another one now, and for its own pseudo-elements.
  void UpdateStylesIn(Element& container, BoxTree& box_tree);
  // For a container that has no size any more: whoever asks for the style of an
  // element in it gets a new one.
  void ClearStylesIn(Element& container);
  // The number of the state that the last update saw. Each state of each
  // document has its own.
  uint64_t Version() const { return version_; }
  // Looks whether anything that styles go by has changed, and gives the number
  // of the state as it is now.
  uint64_t UpdateVersion();

  // What ResolveStyle() asks for.
  Document& GetDocument() const { return *document_; }
  const bindings::RuntimeFeatureSet& features() const { return features_; }
  fonts::FontCache& GetFontCache() const { return *font_cache_; }
  DefaultStyleSheets& GetDefaultStyleSheets() const;
  // The rules that the sheets of the tree of `tree_root`, the document or one
  // of its shadow roots, have. It holds until the next call for the same tree.
  MatchRequest RulesOf(Node& tree_root) const;
  // StyleEngine::FindFunctionAcrossScopes(): the @function of the name that
  // counts in the tree of `tree_root`, or else in the nearest tree around it,
  // and the root of that tree. Both are null without one.
  StyleResolverState::ElementContext::FunctionMatch FindFunction(
      std::u16string_view name,
      const Node* tree_root) const;
  const MediaQueryEvaluator& GetMediaQueryEvaluator() const {
    return evaluator_;
  }
  // What the properties that do not inherit have before any rule.
  const ComputedStyle& InitialStyle() const { return *initial_style_; }
  // Of the document's root element: the scale of the display.
  float InitialZoom() const { return zoom_; }
  const CssToLengthConversionData::ViewportSize& ViewportSize() const {
    return viewport_size_;
  }
  // What the container answers to a feature in style(): `container`, or its
  // part `part` unless that is kPseudoIdNone. Its own style must be up to date.
  KleeneValue EvaluateContainerStyleFeature(Element& container,
                                            PseudoId part,
                                            const MediaQueryExp& feature);
  // The same for a feature of its size. Those around it must be up to date too.
  KleeneValue EvaluateContainerSizeFeature(Element& container,
                                           const MediaQueryExp& feature,
                                           const ContainerSizeValues& size);
  // Whether a style has gone by the size of a container, so that only a layout
  // can tell whether the styles are up to date.
  bool StyleAffectedByLayout() const { return style_affected_by_layout_; }
  void SetStyleAffectedByLayout() { style_affected_by_layout_ = true; }
  // What the root element and the viewport start from.
  const ComputedStyle& InitialStyleForElement() const {
    return *initial_element_style_;
  }
  // The size of the viewport in layout's pixels, which the root box is laid out
  // in.
  PhysicalSize InitialContainingBlockSize() const;
  // The style of the part of `host` that `pseudo_id` names, where
  // user_agent_part.h has one. The host's must be up to date.
  const ComputedStyle& EnsureUserAgentPartStyle(Element& host,
                                                PseudoId pseudo_id);
  bool PrefersDark() const;
  SystemTheme GetSystemTheme() const { return system_theme_; }
  ColorSchemeFlags PageColorSchemes() const { return page_color_schemes_; }
  // StyleEngine::GetCachedRandomBaseValue(): the same for the same key, and for
  // the same element if the key is of one. `part` says which of the user
  // agent's parts of the element it is for, or is kPseudoIdNone.
  double RandomBaseValue(const CssRandomKey& key,
                         Element& element,
                         PseudoId part);

 private:
  // What the two initial styles are made from.
  struct InitialStyleInputs {
    bool operator==(const InitialStyleInputs& other) const = default;

    std::optional<std::u16string> content_language;
    ColorSchemeFlags page_color_schemes = ColorSchemeFlags::kNormal;
    bool design_mode = false;
    bool quirks_mode = false;
  };

  // UpdateStyles() from `root` on.
  void UpdateStylesFrom(Element& root, BoxTree* box_tree);
  // Document::ColorSchemeMetaChanged().
  ColorSchemeFlags FindPageColorSchemes() const;
  void UpdateInitialStyles();
  // The styles that the element's goes by, which must be up to date, and
  // whether its parent is in an element without a box for it.
  StyleParents FindStyleParents(Element& element, bool& is_in_display_none);
  // Element::RecalcOwnStyle(), whose parent must be up to date.
  const ComputedStyle& RecalcStyle(Element& element);
  // The style of the nearest of `ancestor`, the parts that its ancestors have
  // around what is in them, and those ancestors, that has a box. Their styles
  // must be up to date. `style` is that of `ancestor`.
  const ComputedStyle& StyleWithBox(const Element* ancestor,
                                    const ComputedStyle& style);
  // StyleHighlightData::Style() of the element's parent: the nearest ancestor
  // with rules for the highlight, whose own the highlight inherits.
  Element* ParentOfHighlight(const Element& element,
                             PseudoId pseudo_id,
                             std::u16string_view argument);
  // Element::EnsureOwnComputedStyle(), where `parent` is that of the highlight
  // or of the pseudo-element around this one, and null for none.
  const ComputedStyle& RecalcPseudoElementStyle(Element& element,
                                                PseudoId pseudo_id,
                                                std::u16string_view argument,
                                                const ComputedStyle* parent);

  const cppgc::Member<Document> document_;
  const bindings::RuntimeFeatureSet features_;
  const raw_ref<fonts::FontCache> font_cache_;
  const CssToLengthConversionData::ViewportSize viewport_size_;
  // The scale of the display.
  const float zoom_;
  const SystemTheme system_theme_;
  MediaValues media_values_;
  const MediaQueryEvaluator evaluator_;

  uint64_t version_ = 0;
  // What `version_` was raised for.
  uint64_t dom_tree_version_ = 0;
  uint64_t flat_tree_version_ = 0;
  uint64_t style_version_ = 0;
  // Raised when `media_values_` change.
  uint64_t media_version_ = 1;

  // None before the first update.
  std::optional<InitialStyleInputs> initial_style_inputs_;
  scoped_refptr<const ComputedStyle> initial_style_;
  // InitialStyleForElement().
  scoped_refptr<const ComputedStyle> initial_element_style_;
  ColorSchemeFlags page_color_schemes_ = ColorSchemeFlags::kNormal;
  bool style_affected_by_layout_ = false;

  // What containers answered to features while the outermost question of
  // EvaluateContainerStyleFeature() is open. A function that asks the next
  // container of itself more than once would double the questions with each
  // one.
  std::map<std::tuple<const Element*, PseudoId, const MediaQueryExp*>,
           KleeneValue>
      container_answers_;
  bool is_asking_container_ = false;

  // Those that all elements share.
  RandomBaseValues random_base_values_;

  // What stands for each part of a control from kPseudoIdPlaceholder to
  // kPseudoIdPickerSelect, once it was asked for.
  std::array<cppgc::Member<Element>,
             kPseudoIdPickerSelect - kPseudoIdPlaceholder + 1>
      user_agent_parts_;
};

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_ENGINE_H_
