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
// A change of the tree, an attribute, a state or a sheet raises a number, and
// marks the elements whose styles it can reach (style_invalidation.h). The next
// read of a style brings the styles of the element and its ancestors up to
// date, and no others, unlike Blink, which updates all that a change can reach
// before a frame. So a page that reads no style costs nothing here.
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
#include <utility>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_token.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_values.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/element_rule_collector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/style_version.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/style/color_scheme_flags.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/default_style_sheets.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/rule_features.h"
#include "mitto/style/rule_set.h"
#include "mitto/style/style_initial_data.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/style_tree_id.h"
#include "mitto/style/system_colors.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "ui/gfx/geometry/size_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace fonts {
class FontCache;
class FontCopies;
}  // namespace fonts

class ActiveInterpolations;
class BoxTree;
class Color;
class CssAnimations;
class CounterStyleMap;
class CssFontSelector;
class CssRandomKey;
class Document;
class Element;
class FontFaceCache;
class Node;
class WebFontFetches;
class Window;
struct PageStart;
struct PositioningContext;
struct ScopedCssName;
struct ScrollbarState;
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

  // The caller's copies of the font files of the Page's Machine, before the
  // first document of the process makes its style engine. Without them, all
  // text is shaped by the Machine's numbers.
  static void SetFontCopies(scoped_refptr<fonts::FontCopies> copies);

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
  // Element::StyleForPseudoElement(): what the style of a pseudo-element of it
  // is in a box with the style `parent`, for one whose place only its box
  // tells, such as ::first-letter. The styles must be up to date. Whether it
  // has a box is for the caller to say, not for IsEnsuredInDisplayNone().
  scoped_refptr<const ComputedStyle> StyleForPseudoElement(
      Element& element,
      PseudoId pseudo_id,
      const ComputedStyle& parent);
  // The style that `element`'s ::-webkit-scrollbar gives `scrollbar`, which is
  // one of a box with the style `parent`. The styles must be up to date.
  scoped_refptr<const ComputedStyle> StyleForScrollbar(
      Element& element,
      const ScrollbarState& scrollbar,
      const ComputedStyle& parent);
  // The styles of all elements that have a box, or could have one. `box_tree`
  // hears of each, parents first, or is null where nobody needs the boxes.
  void UpdateStyles(BoxTree* box_tree = nullptr);
  // RecalcStyleForSizeContainer(): the same for all in `container`, whose size
  // is another one now, and for its own pseudo-elements.
  void UpdateStylesIn(Element& container, BoxTree& box_tree);
  // The same for all in `hiding`, whose content the last update has left out,
  // and which `box_tree` leaves in now.
  void UpdateStylesInHiddenContent(Element& hiding, BoxTree& box_tree);
  // UpdateStyleAndLayoutTreeForOutOfFlow(): the same for a positioned element,
  // for which layout knows what `positioning` says, and all in it.
  void UpdateStylesForOutOfFlow(Element& element,
                                const PositioningContext& positioning,
                                BoxTree& box_tree);
  // For a container that has no size any more: whoever asks for the style of an
  // element in it gets a new one.
  void ClearStylesIn(Element& container);
  // Whether an element in `container`, which has its new style, is to get
  // another one for a change of its own or for other rules, or has none yet.
  // Those that ClearStylesIn() left without one count if `counts_cleared`.
  bool HasOutdatedStylesIn(Element& container, bool counts_cleared);
  // The number of the state that the last update saw. Each state of each
  // document has its own.
  uint64_t Version() const { return version_; }
  // The version from which on all styles are made again.
  uint64_t ValidFrom() const { return valid_from_; }
  // Looks whether anything that styles or boxes go by has changed, and gives
  // the number of the state as it is now.
  uint64_t UpdateVersion();
  // InitialStyle() and InitialStyleForElement() by the document as it is now.
  // UpdateVersion() does this too.
  void UpdateInitialStyles();

  // What style_invalidation.h tells of a change of the document.
  //
  // Every style is out of date.
  void DidChangeEverything();
  bool IsEverythingOutdated() const {
    return is_everything_outdated_ || is_viewport_outdated_;
  }
  // Those that `reach` takes in, from the element on.
  void DidChange(Element& element, StyleReach reach);
  // Element::SetNeedsAnimationStyleRecalc(): the same for what animates the
  // element, which starts and cancels no transition of it.
  void DidAnimate(Element& element);

  // How many styles of elements were made.
  uint64_t MadeStyleCount() const { return made_style_count_; }
  // A script has read the style of an element in a document that animates
  // nothing yet. If the first transition comes in the same task, that is what
  // it starts from. `made_style_count` is the one from before the read: if that
  // made none, Chrome has left all others alone too.
  void DidReadStyle(uint64_t made_style_count);
  // The document, which `window` shows, is about to use its first animation.
  void WillAnimateStyles(const Window& window);
  // Those of all that is in the element.
  void DidChangeContentOf(Element& element);
  // None, but another element or text may be there, which boxes go by.
  void DidChangeTree();
  // Whether something has changed since the last update.
  bool AwaitsUpdate() const { return has_changed_ || is_everything_outdated_; }
  // Document::NeedsLayoutTreeUpdate() in Blink once the viewport has another
  // size: whether something else has changed too, or a rule goes by that size.
  bool AwaitsUpdateAfterResize() const {
    return has_changed_ || is_everything_outdated_ ||
           media_query_result_flags_.is_viewport_dependent;
  }
  // What all rules that the styles go by ask about.
  const RuleFeatures& Features() const { return rule_features_; }
  bool AsksForSiblingsBefore() const {
    return asks_for_sibling_numbers_ || rule_features_.AskForSiblingsBefore();
  }
  bool AsksForSiblingsAfter() const {
    return asks_for_sibling_numbers_ || rule_features_.AskForSiblingsAfter();
  }
  // Whether the directions of elements go by their text.
  bool AsksForTextDirection() const { return asks_for_text_direction_; }

  // What styles turn out to go by while they are resolved, from then on:
  // sibling-index() and sibling-count(), the text of elements, and the styles
  // and sizes of containers.
  void DidAskForSiblingNumbers() { asks_for_sibling_numbers_ = true; }
  void DidAskForTextDirection() { asks_for_text_direction_ = true; }
  void DidAskForContainers() { asks_for_containers_ = true; }
  void DidAskForScrollState() { asks_for_scroll_state_ = true; }
  // Whether a style has gone by the scroll-state() of a container, which each
  // frame finds after its layout.
  bool AsksForScrollState() const { return asks_for_scroll_state_; }

  // What ResolveStyle() asks for.
  Document& GetDocument() const { return *document_; }
  const bindings::RuntimeFeatureSet& features() const { return features_; }
  fonts::FontCache& GetFontCache() const { return *font_cache_; }
  // What gives the document's own faces to its text, and the faces.
  fonts::FontSelector* GetFontSelector() const;
  FontFaceCache& GetFontFaceCache() const { return *font_face_cache_; }
  WebFontFetches& GetWebFontFetches() const { return *web_font_fetches_; }
  // The faces are others, or one of them gives another font: what goes by them
  // is out of date.
  void FontsNeedUpdate(fonts::FontInvalidationReason reason);
  // Whether text may have a face load, or text of `style`.
  bool MayLoadFonts() const;
  bool MayLoadFontsOf(const ComputedStyle& style) const;
  // The user agent's rules in `sheet`.
  const scoped_refptr<const RuleSet>& DefaultRules(DefaultStyleSheet sheet);
  // Those of `text`, a style sheet that the browser makes for the document.
  scoped_refptr<const RuleSet> UserAgentRulesOf(std::u16string_view text) const;
  // The rules that the sheets of the tree of `tree_root`, the document or one
  // of its shadow roots, have. It holds until the next call for the same tree.
  MatchRequest RulesOf(Node& tree_root);
  // The tree of `tree_root`, the document or one of its shadow roots, and null
  // for an element that stands for a shadow root of Chrome's own.
  StyleTreeId TreeIdOf(const Node& tree_root) const;
  // The root of the tree, out of those whose sheets can give `element` a value,
  // its own or one that it inherits. Null for null, and for a tree that is no
  // longer around it.
  const Node* FindTreeRoot(StyleTreeId tree, const Element& element) const;
  // StyleEngine::FindFunctionAcrossScopes(): the @function of the name that
  // counts in the tree of `tree_root`, or else in the nearest tree around it,
  // and the root of that tree. Both are null without one.
  StyleResolverState::ElementContext::FunctionMatch FindFunction(
      std::u16string_view name,
      const Node* tree_root);
  // ResolvePositionTryRule(): the same for an @position-try that a value of
  // `element` names. Null without one.
  const StyleRulePositionTry* FindPositionTryRule(const ScopedCssName& name,
                                                  const Element& element);
  // StyleResolver::FindKeyframesRule(): the @keyframes that `name` stands for
  // in the animation-name of `element`, and the tree of its sheet. Both are
  // null without one. `name_tree` is the tree of the declaration that gives the
  // name, or null for one that no tree gives.
  struct KeyframesMatch {
    scoped_refptr<const StyleRuleKeyframes> rule;
    StyleTreeId tree;
  };
  KeyframesMatch FindKeyframesRule(const Element& element,
                                   std::u16string_view name,
                                   const Node* name_tree);
  // Whether some tree has had other @position-try rules since the last call.
  bool TakeHasNewPositionTryRules();
  // The counter styles that a value of `element` out of a sheet of `tree` can
  // name: those of the tree, of the trees around it and Chrome's.
  scoped_refptr<const CounterStyleMap> CounterStylesFor(StyleTreeId tree,
                                                        const Element& element);
  // StyleResolver::StyleForInterpolations(): what the style of the element, or
  // of its pseudo-element that is not kPseudoIdNone, would be if its animations
  // did only `interpolations` to it. The document's styles must be up to date,
  // and stay as they are.
  scoped_refptr<const ComputedStyle> StyleForInterpolations(
      Element& element,
      PseudoId pseudo_id,
      const ActiveInterpolations& interpolations);
  // StyleResolver::ComputeValue(): the computed value that a declaration of no
  // custom property has there, where the style is `base_style`, or null.
  scoped_refptr<const CssValue> ComputeValue(Element& element,
                                             PseudoId pseudo_id,
                                             const ComputedStyle& base_style,
                                             const CssPropertyValue& property);

  // For CssTransitions, while the style of the element is made.
  //
  // How a transition of `property` gets from `start` to `end`, which are both
  // of a style.
  InterpolationWay FindInterpolationWay(Element& element,
                                        PseudoId pseudo_id,
                                        const CssPropertyName& property,
                                        const KeyframeValue& start,
                                        const KeyframeValue& end);
  // `base_style` with `interpolations` on top.
  scoped_refptr<const ComputedStyle> StyleWithTransitions(
      Element& element,
      PseudoId pseudo_id,
      const ComputedStyle& base_style,
      const ActiveInterpolations& interpolations);
  // CSSAnimations::EnsureAfterChangeStyle(): the style without any animation of
  // its own or of what it is in up to `root`, an ancestor or the element of the
  // pseudo-element. `positioning` is as for ResolveStyle().
  scoped_refptr<const ComputedStyle> StyleWithoutAnimationsAround(
      Element& element,
      PseudoId pseudo_id,
      Element& root,
      bool with_starting_style,
      const PositioningContext* positioning);
  // The longhands that `transition: all` stands for, by their IDs. The value of
  // some goes over into no other, which those of `with_discrete` do too.
  const std::vector<CssPropertyId>& PropertiesForTransitionAll(
      bool with_discrete);
  // Whether the property inherits in the document.
  bool IsInherited(const CssPropertyName& property) const;

  // PostStyleUpdateScope::GetOldStyle(): the style that the element, or its
  // pseudo-element that is not kPseudoIdNone, had when the scope began, and
  // null for one that had no box and was hidden by nothing of its own. A style
  // may be made more than once in a scope.
  scoped_refptr<const ComputedStyle> OldStyleOf(Element& element,
                                                PseudoId pseudo_id);

  // For PostStyleUpdateScope. Returns false in one that is in another.
  bool BeginAnimationUpdate();
  void ApplyAnimationUpdates();
  void EndAnimationUpdate();
  // Whether a style that is made now can start or change CSS animations and
  // transitions.
  bool IsInAnimationUpdate() const { return is_in_animation_update_; }
  // These have an update that waits for the end of the scope. The next style of
  // the element may drop it again.
  void AddAnimationUpdate(CssAnimations& animations);
  // The style of `element` was made outside such a scope, and would have
  // changed its CSS animations or those of its pseudo-elements. The next scope
  // has it made again.
  void DidMissAnimationUpdate(Element& element);
  // CSSAnimations::Cancel(): the box goes that `element`, or its pseudo-element
  // that is not kPseudoIdNone, has. In a scope this waits for the end, as a
  // later style may give it a box again.
  void CancelCssAnimations(Element& element, PseudoId pseudo_id);
  // The same for all its pseudo-elements, and for the element too unless
  // `pseudo_elements_only`.
  void CancelCssAnimationsOf(Element& element, bool pseudo_elements_only);
  // The same for all in `element` that lies in hidden content, where the way
  // down of the box tree does not go.
  void CancelCssAnimationsInHiddenContent(Element& element);
  // Whether the animations do what changed right now. The styles have it.
  bool IsApplyingAnimations() const { return is_applying_animations_; }

  const MediaQueryEvaluator& GetMediaQueryEvaluator() const {
    return evaluator_;
  }
  // What the properties that do not inherit have before any rule.
  const ComputedStyle& InitialStyle() const { return *initial_style_; }
  // Of the document's root element: the window's LayoutZoomFactor().
  float InitialZoom() const { return zoom_; }
  const CssToLengthConversionData::ViewportSize& ViewportSize() const {
    return viewport_size_;
  }
  // What `container` answers to a feature in style(). Its own style must be up
  // to date.
  KleeneValue EvaluateContainerStyleFeature(Element& container,
                                            const MediaQueryExp& feature);
  // The same for a feature of its size. Those around it must be up to date too.
  // `flags` gets what its lengths go by.
  KleeneValue EvaluateContainerSizeFeature(
      Element& container,
      const MediaQueryExp& feature,
      const ContainerSizeValues& size,
      CssToLengthConversionData::Flags& flags);
  // Whether a style has gone by the size of a container, so that only a layout
  // can tell whether the styles are up to date.
  bool StyleAffectedByLayout() const { return style_affected_by_layout_; }
  void SetStyleAffectedByLayout() { style_affected_by_layout_ = true; }
  // Whether any rule so far was in an @container, as no sheet that goes takes
  // that back.
  bool MayHaveContainerRules() const { return may_have_container_rules_; }
  // LayoutUpgrade::ShouldUpgrade() for any update so far. Blink lays out for
  // some styles that are right here without a layout: for what is in a size
  // container, whether or not a rule asks for its size, and for a rule that
  // asks for one where there is none.
  bool HadLayoutUpgradeInBlink() const {
    return had_layout_upgrade_in_blink_ || style_affected_by_layout_;
  }
  void SetHadLayoutUpgradeInBlink() { had_layout_upgrade_in_blink_ = true; }
  // What the root element and the viewport start from.
  const ComputedStyle& InitialStyleForElement() const {
    return *initial_element_style_;
  }
  // How large the unit, such as ex or lh, is in the font that the viewport has,
  // in CSS pixels, as media queries take it.
  double SizeOfInitialFont(CssUnit unit);
  // The size of the viewport in layout's pixels, which the root box is laid out
  // in.
  PhysicalSize InitialContainingBlockSize() const;
  // The style of the slot that stands for the shadow tree of `host`, one that
  // HasPlainUserAgentSlot() names. The host's must be up to date.
  const ComputedStyle& EnsureUserAgentSlotStyle(Element& host);
  bool PrefersDark() const;
  // StyleEngine::SetOwnerColorScheme(), for the document of a frame, whose
  // preferred color scheme goes by the element that holds the frame.
  void SetPrefersDark(bool prefers_dark);
  // StyleEngine::InvalidateInitialStyle(): the frame of the document has
  // another LayoutZoomFactor().
  void SetInitialZoom(float zoom);
  // The viewport of the document of a frame has another size, in CSS pixels:
  // what goes by it is out of date.
  void SetViewportSize(const gfx::SizeF& size);
  // Whether the viewport's size can decide which rules count, or what a
  // registered property starts with: ParentLayoutUpgrade::ShouldUpgrade() asks
  // both of a frame's document. Both look at the document's sheets as they are
  // by now, and the first also at those of the shadow trees that
  // Document::UpdateRulesOfShadowTrees() has asked for.
  bool MayHaveViewportDependentMediaQueries();
  bool HasViewportDependentPropertyRegistrations();
  SystemTheme GetSystemTheme() const { return system_theme_; }
  ColorSchemeFlags PageColorSchemes() const { return page_color_schemes_; }
  // StyleEngine::GetCachedRandomBaseValue(): the same for the same key, and for
  // the same element if the key is of one.
  double RandomBaseValue(const CssRandomKey& key, Element& element);

 private:
  // What the two initial styles are made from.
  struct InitialStyleInputs {
    bool operator==(const InitialStyleInputs& other) const = default;

    scoped_refptr<const StyleInitialData> initial_data;
    std::optional<std::u16string> content_language;
    ColorSchemeFlags page_color_schemes = ColorSchemeFlags::kNormal;
    bool design_mode = false;
    bool prefers_dark = false;
    bool quirks_mode = false;
  };

  // Brings the faces of the document's @font-face rules up to date with the
  // rules that `request` has.
  void UpdateFontFaces(const MatchRequest& request);
  // FontsNeedUpdate() without the word to those that wait for a change.
  void InvalidateFonts(fonts::FontInvalidationReason reason);
  // An @property rule of the document's own sheets.
  struct PropertyRule {
    bool operator==(const PropertyRule& other) const = default;

    scoped_refptr<const StyleRuleProperty> rule;
    uint16_t layer_order = 0;
  };

  // The rules may be others. Each tree tells of its own when it is next asked
  // for them, before a style goes by them.
  void CollectRulesAgain();
  // UpdateStyles() from `root` on, up to `last` if it is not null.
  void UpdateStylesFrom(Element& root,
                        BoxTree* box_tree,
                        const Element* last = nullptr);
  // A table in quirks mode takes the color of the last body that got a style
  // before it. Chrome renews all styles in the order of the document, so that
  // those up to the last body come first, whichever is asked for.
  void UpdateStylesUpToLastBody();
  // Those of all documents of a Page.
  DefaultStyleSheets& GetDefaultStyleSheets() const;
  // Adds what the rules ask about to `rule_features_`, once.
  void AddFeaturesOf(const RuleSet& rules, bool with_structure);
  // Document::ColorSchemeMetaChanged().
  ColorSchemeFlags FindPageColorSchemes() const;
  // Registers the custom properties of the document's @property rules, if those
  // are others than at the last update.
  void UpdateDeclaredProperties();
  // StyleEngine::MaybeCreateAndGetInitialData()
  void UpdateInitialData();
  // The styles that the element's goes by, which must be up to date, and
  // whether its parent is in an element without a box for it.
  StyleParents FindStyleParents(Element& element, bool& is_in_display_none);
  // The same for one that is animated, or its pseudo-element.
  StyleParents FindAnimationParents(Element& element, PseudoId pseudo_id);
  // Brings the element's style, whose parent's must be up to date, up to date.
  const ComputedStyle& UpdateStyle(Element& element);
  // Something that StyleVersion() does not count did.
  void DidPutStylesOutOfDate();
  // Whether the element's last style is also that of this version, unless a
  // mark of the element itself says that it is out of date.
  bool IsOnlyOutdatedByMarks(Element& element, Element* parent) const;
  // The element's style for this version, after those of the elements around
  // it. Null where no flat tree of the document has it.
  const ComputedStyle* UpdateStyleWithAncestors(Element& element);
  // Element::RecalcOwnStyle().
  scoped_refptr<const ComputedStyle> RecalcStyle(
      Element& element,
      const PositioningContext* positioning = nullptr);
  // The style of the nearest of `ancestor`, the parts that its ancestors have
  // around what is in them, and those ancestors, that has a box. Their styles
  // must be up to date. `style` is that of `ancestor`.
  const ComputedStyle& StyleWithBox(const Element* ancestor,
                                    const ComputedStyle& style);
  // The style of what the box of the pseudo-element is in. That of the element
  // must be up to date.
  const ComputedStyle& LayoutParentOfPseudoElement(const Element& element,
                                                   PseudoId pseudo_id);
  // StyleHighlightData::Style() of the element's parent: the nearest ancestor
  // with rules for the highlight, whose own the highlight inherits.
  Element* ParentOfHighlight(const Element& element,
                             PseudoId pseudo_id,
                             std::u16string_view argument);
  // Has OldStyleOf() stay the same once the box tree has the new style, where
  // layout may go on to make that again.
  void KeepOldStyle(Element& element, PseudoId pseudo_id);
  // Element::EnsureOwnComputedStyle(), where `parent` is that of the highlight
  // or of the pseudo-element around this one, and null for none.
  const ComputedStyle& RecalcPseudoElementStyle(
      Element& element,
      PseudoId pseudo_id,
      std::u16string_view argument,
      const ComputedStyle* parent,
      const PositioningContext* positioning = nullptr);

  scoped_refptr<const CounterStyleMap> CounterStylesOf(const Node& tree_root);

  const cppgc::Member<Document> document_;
  const bindings::RuntimeFeatureSet features_;
  const raw_ref<fonts::FontCache> font_cache_;
  const cppgc::Member<FontFaceCache> font_face_cache_;
  const cppgc::Member<WebFontFetches> web_font_fetches_;
  const scoped_refptr<CssFontSelector> font_selector_;
  CssToLengthConversionData::ViewportSize viewport_size_;
  // The window's LayoutZoomFactor().
  float zoom_;
  const SystemTheme system_theme_;
  MediaValues media_values_;
  // Of every query so far, as no rule that goes takes its own back.
  MediaQueryResultFlags media_query_result_flags_;
  const MediaQueryEvaluator evaluator_;

  uint64_t version_ = 0;
  // The StyleVersion() that it is of.
  uint64_t style_version_ = 0;
  // Styles of earlier versions are out of date.
  uint64_t valid_from_ = 0;
  // Whether the next update has another version, and whether it keeps no style.
  bool has_changed_ = true;
  bool is_everything_outdated_ = true;
  // Whether it keeps none, but only because the viewport has another size.
  bool is_viewport_outdated_ = false;
  // Whether the fonts are others since the last update, and the version from
  // which styles are up to date that go by the metrics of a font.
  bool fonts_need_update_ = false;
  uint64_t fonts_valid_from_ = 0;
  // The RuleSet::Id()s of the document's rules and its @font-face rules, as
  // `font_face_cache_` has them.
  std::vector<uint64_t> font_face_rule_sets_;
  std::vector<scoped_refptr<const StyleRuleFontFace>> font_face_rules_;

  RuleFeatures rule_features_;
  // The rules that `rule_features_` has.
  absl::flat_hash_set<uint64_t> rules_with_features_;
  bool asks_for_sibling_numbers_ = false;
  bool asks_for_text_direction_ = false;
  bool asks_for_containers_ = false;
  bool asks_for_scroll_state_ = false;

  // Raised when each tree collects its rules again: when `media_values_` change
  // and when `rule_features_` start anew.
  uint64_t rules_version_ = 1;

  // The @property rules as of `property_rules_version_`, a `rules_version_`.
  std::vector<PropertyRule> property_rules_;
  uint64_t property_rules_version_ = 0;
  // Null while the document registers no custom property. It is of the version
  // `initial_data_version_` of the registry.
  scoped_refptr<const StyleInitialData> initial_data_;
  uint64_t initial_data_version_ = 0;
  // Whether an initial value in it has a unit of the viewport.
  bool initial_data_goes_by_viewport_ = false;
  CssToLengthConversionData::ViewportSize initial_data_viewport_size_;

  // None before the first update.
  std::optional<InitialStyleInputs> initial_style_inputs_;
  scoped_refptr<const ComputedStyle> initial_style_;
  // InitialStyleForElement().
  scoped_refptr<const ComputedStyle> initial_element_style_;
  ColorSchemeFlags page_color_schemes_ = ColorSchemeFlags::kNormal;
  bool style_affected_by_layout_ = false;
  bool had_layout_upgrade_in_blink_ = false;
  bool may_have_container_rules_ = false;
  bool has_new_position_try_rules_ = false;

  uint64_t made_style_count_ = 0;
  // The version from which on a style is one that a script has read in the task
  // `task_of_last_read_`, or 0 for none, as since an update of all styles.
  uint64_t first_read_version_ = 0;
  uint32_t task_of_last_read_ = 0;
  // StyleVersion() at the last update of all styles, and the first change since
  // then that put a style out of date in another way, if there was one.
  uint64_t style_version_of_update_ = 0;
  std::optional<StyleChangeTask> first_change_;
  // Whether a frame may have shown other styles since then, before the
  // document's first animation.
  bool has_outdated_box_styles_ = false;

  bool is_in_animation_update_ = false;
  bool is_applying_animations_ = false;
  // AddAnimationUpdate()'s, in the order of their styles.
  HeapVector<CssAnimations> animation_updates_;
  // OldStyleOf()'s of the styles that may be made again. No script runs in a
  // scope, so that the elements stay in the tree, which keeps them alive.
  CPPGC_PLUGIN_IGNORE("The tree holds the elements, as no script runs.")
  std::map<std::pair<const Element*, PseudoId>,
           scoped_refptr<const ComputedStyle>>
      old_styles_;
  // PropertiesForTransitionAll()'s, empty until they are asked for: without
  // those that are discrete, and with them.
  std::array<std::vector<CssPropertyId>, 2> properties_for_transition_all_;
  WeakHeapVector<Element> missed_animation_updates_;

  // What containers answered to features while the outermost question of
  // EvaluateContainerStyleFeature() is open. A function that asks the next
  // container of itself more than once would double the questions with each
  // one.
  CPPGC_PLUGIN_IGNORE("The tree holds the containers, as no script runs.")
  std::map<std::pair<const Element*, const MediaQueryExp*>, KleeneValue>
      container_answers_;
  bool is_asking_container_ = false;

  // Those that all elements share.
  RandomBaseValues random_base_values_;
};

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_ENGINE_H_
