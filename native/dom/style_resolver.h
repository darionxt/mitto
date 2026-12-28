// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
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
// The computed style of an element: the rules that match it, in the order of
// the cascade's origins and trees, then the cascade, and what Chrome changes
// for the element's kind and its place in the tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.h

#ifndef MITTO_DOM_STYLE_RESOLVER_H_
#define MITTO_DOM_STYLE_RESOLVER_H_

#include <optional>
#include <string_view>

#include "base/containers/span.h"
#include "base/functional/function_ref.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/media_query.h"
#include "mitto/dom/element_rule_collector.h"
#include "mitto/fonts/font_description.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/interpolation/interpolation.h"

namespace mitto {

class ActiveInterpolations;
class AnchorEvaluator;
class CssPropertyValueSet;
class Element;
class StyleEngine;
struct ContainerSizeValues;
struct ScrollbarState;
struct UserAgentPart;

// The styles that the style of an element or a pseudo-element goes by.
struct StyleParents {
  STACK_ALLOCATED();

 public:
  // Those of the element's parent in the flat tree and of its nearest ancestor
  // there with a box, or what the document gives the root element. The parent
  // of a pseudo-element is its element, but a highlight's is the same highlight
  // of the element's parent.
  const ComputedStyle& parent;
  const ComputedStyle& layout_parent;
  // Null for the root element itself.
  const ComputedStyle* root = nullptr;
  // The element's own, for a highlight.
  const ComputedStyle* originating = nullptr;
};

// StyleResolver::SetZoomedInitialLineWidths(): the initial widths of borders,
// outlines and gap rules where lengths have that zoom.
void SetZoomedInitialLineWidths(float zoom, ComputedStyleBuilder& builder);

// StyleResolver::CreateComputedStyleBuilderInheritingFrom() of `host_style`,
// that of the host of a shadow tree of the user agent's: what a style in the
// tree has beside what it inherits.
void SetUpStyleInShadowTree(const ComputedStyle& host_style,
                            const StyleEngine& engine,
                            ComputedStyleBuilder& builder);

// What layout knows about a positioned box when it asks for the style again, as
// Blink's StyleRecalcContext has it.
struct PositioningContext {
  STACK_ALLOCATED();

 public:
  AnchorEvaluator& anchor_evaluator;
  // The declarations of the fallback that is tried, or null: those of
  // @position-try or position-area, and those of its tactics.
  const CssPropertyValueSet* try_set = nullptr;
  const CssPropertyValueSet* try_tactics_set = nullptr;
};

// StyleResolver::ResolveStyle(). `part` says what `element` stands for, and is
// null where it is itself. `is_in_display_none` is whether the element is in an
// element with no box for it, and its style is only there to be read.
// `positioning` is null outside of layout.
scoped_refptr<const ComputedStyle> ResolveStyle(
    Element& element,
    const UserAgentPart* part,
    const StyleParents& parents,
    bool is_in_display_none,
    StyleEngine& engine,
    const PositioningContext* positioning = nullptr);

// The same for a pseudo-element of `element`, which has the style whether or
// not it is there. `argument` is the name in the parentheses of ::highlight()
// and of a view transition's pseudo-elements.
scoped_refptr<const ComputedStyle> ResolvePseudoElementStyle(
    Element& element,
    PseudoId pseudo_id,
    std::u16string_view argument,
    const StyleParents& parents,
    StyleEngine& engine,
    const PositioningContext* positioning = nullptr);

// The style that `element`'s ::-webkit-scrollbar gives `scrollbar`.
scoped_refptr<const ComputedStyle> ResolveScrollbarStyle(
    Element& element,
    const ScrollbarState& scrollbar,
    const StyleParents& parents,
    StyleEngine& engine);

// StyleResolver::StyleForInterpolations(): the style of `element`, or of its
// pseudo-element that is not kPseudoIdNone, with `interpolations` in place of
// what its animations do. As in Blink, it is as the cascade leaves it, so that
// a floating element may still be inline.
scoped_refptr<const ComputedStyle> StyleForInterpolations(
    Element& element,
    PseudoId pseudo_id,
    const StyleParents& parents,
    const ActiveInterpolations& interpolations,
    StyleEngine& engine);

// StyleResolver::ResolveBaseStyle(): the same style without any animation, and
// with what the rules in @starting-style give it for StartingStyle::kApplied.
scoped_refptr<const ComputedStyle> ResolveBaseStyle(
    Element& element,
    PseudoId pseudo_id,
    const StyleParents& parents,
    ElementRuleCollector::StartingStyle starting_style,
    StyleEngine& engine,
    const PositioningContext* positioning = nullptr);

// StyleResolver::BeforeChangeStyleForTransitionUpdate(): `base_style` of the
// element, or of its pseudo-element, with `interpolations` on top.
scoped_refptr<const ComputedStyle> StyleWithTransitions(
    Element& element,
    PseudoId pseudo_id,
    const StyleParents& parents,
    const ComputedStyle& base_style,
    const ActiveInterpolations& interpolations,
    StyleEngine& engine);

// How a transition of `property` there gets from `start` to `end`, both of a
// style.
InterpolationWay FindInterpolationWay(Element& element,
                                      PseudoId pseudo_id,
                                      const StyleParents& parents,
                                      const CssPropertyName& property,
                                      const KeyframeValue& start,
                                      const KeyframeValue& end,
                                      StyleEngine& engine);

// StyleResolver::ComputeValue(): the computed value of `property`, which is no
// custom property, on an element or a pseudo-element of it whose style is
// `base_style`. Null if it has none.
scoped_refptr<const CssValue> ComputeValue(Element& element,
                                           PseudoId pseudo_id,
                                           const StyleParents& parents,
                                           const ComputedStyle& base_style,
                                           const CssPropertyValue& property,
                                           StyleEngine& engine);

// The style of a slot in a shadow tree of the user agent's that no rule names,
// where `parent` is that of the part that it is in, or of the host for
// ShadowBoundary::kCrossed: `display: contents` and what it inherits.
scoped_refptr<const ComputedStyle> ResolveUserAgentSlotStyle(
    const ComputedStyle& parent,
    ComputedStyleBuilder::ShadowBoundary shadow_boundary,
    const StyleEngine& engine);

// ComputeFont(): what a script asks of a font by `font`, what a value of the
// font shorthand sets, in the document of `engine`. Relative values go by the
// root element's style as the document's last update left it, or by the initial
// one before the first. As FontStyleResolver::ComputeFont() has it, a document
// without a root takes no value that goes by an element, which gives nullopt.
std::optional<fonts::FontDescription> ComputeFont(
    base::span<const CssPropertyValue> font,
    StyleEngine& engine);

// CanHaveGeneratedChildren(): whether that pseudo-element of `element`, whose
// own style is `style` and which has a box, has a box too if it is there.
bool TakesBoxOfPseudoElement(const Element& element,
                             const ComputedStyle& style,
                             PseudoId pseudo_id);

// What a style() in @container comes to for `container`, whose style is
// `style`, and which `part` may say what it stands for.
KleeneValue EvaluateContainerStyleFeature(Element& container,
                                          const UserAgentPart* part,
                                          const ComputedStyle& style,
                                          const StyleParents& parents,
                                          const MediaQueryExp& feature,
                                          StyleEngine& engine);

// What a feature of its size in @container comes to for `container`, whose size
// is `size` and whose style is up to date, as are those around it. `flags` gets
// what its lengths go by.
KleeneValue EvaluateContainerSizeFeature(
    Element& container,
    const MediaQueryExp& feature,
    const ContainerSizeValues& size,
    CssToLengthConversionData::Flags& flags,
    StyleEngine& engine);

// SVGLengthConversionData: calls `convert` with what the lengths in the
// attributes of `element`, an element of SVG, go by. `style` is that of the
// nearest box to it.
void ConvertAttributeLengths(
    Element& element,
    const ComputedStyle& style,
    StyleEngine& engine,
    base::FunctionRef<void(const CssToLengthConversionData&)> convert);

// CanHaveGeneratedChildren(): whether the box of `element`, if it has one,
// takes the box of a pseudo-element of it.
bool TakesGeneratedBoxes(const Element& element);

// Whether a rule gives a declaration to that pseudo-element.
bool HasRulesForPseudoElement(Element& element,
                              PseudoId pseudo_id,
                              std::u16string_view argument,
                              StyleEngine& engine);

}  // namespace mitto

#endif  // MITTO_DOM_STYLE_RESOLVER_H_
