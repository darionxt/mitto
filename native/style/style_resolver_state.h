// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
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
// What the cascade of one element, or of a pseudo-element of it, works with:
// the styles around it, the style that it builds, and what that style's
// lengths and fonts go by so far.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver_state.h
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver_state.cc
// Upstream: third_party/blink/renderer/core/css/resolver/element_resolve_context.h

#ifndef MITTO_STYLE_STYLE_RESOLVER_STATE_H_
#define MITTO_STYLE_STYLE_RESOLVER_STATE_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/stack_allocated.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_value.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/style/color_scheme_flags.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/system_colors.h"

namespace mitto {

class AnchorEvaluator;
class ContainerQuerySet;
class MediaQuerySet;
class Node;
class PropertyRegistration;
class PropertyRegistry;
class StyleRuleFunction;

class StyleResolverState {
  STACK_ALLOCATED();

 public:
  // What only the element itself can tell.
  class ElementContext : public CssToLengthConversionData::ElementContext {
   public:
    // Whether the element can have the look that a style sheet starts from, as
    // the value of appearance asks for.
    virtual bool SupportsBaseAppearance(AppearanceValue appearance) const = 0;
    // Whether the element is the ::file-selector-button of another.
    virtual bool IsFileSelectorButton() const = 0;

    // The document, or null in a test without one.
    virtual const Node* Document() const = 0;
    // The attribute that attr(`name`) asks for, or null: one without a
    // namespace, of the element itself even for a pseudo-element of it.
    virtual const std::u16string* FindAttribute(
        std::u16string_view name) const = 0;
    // The function that --name() in a sheet of the tree `tree`, or of none for
    // null, calls, and the tree of the sheet that defines it.
    struct FunctionMatch {
      STACK_ALLOCATED();

     public:
      const StyleRuleFunction* function = nullptr;
      const Node* tree = nullptr;
    };
    virtual FunctionMatch FindFunction(std::u16string_view name,
                                       const Node* tree) const = 0;
    virtual bool MatchesMediaQueries(const MediaQuerySet& queries) const = 0;
    virtual bool MatchesContainerQueries(
        const ContainerQuerySet& queries) const = 0;

   protected:
    ~ElementContext() = default;
  };

  // How wide the scrollbars are that take room from what they are in: 0 for
  // those that lie over it.
  struct ScrollbarThickness {
    int normal = 0;
    int thin = 0;
  };

  // All that is pointed to outlives the state.
  struct Options {
    STACK_ALLOCATED();

   public:
    const bindings::RuntimeFeatureSet& features;
    fonts::FontCache& font_cache;
    // Null if the document can have no faces of its own.
    fonts::FontSelector* font_selector = nullptr;
    const ElementContext& element;
    // Null but while layout places the box.
    AnchorEvaluator* anchor_evaluator = nullptr;
    // What the properties that do not inherit have before any rule.
    const ComputedStyle& initial_style;
    // Where there is no parent, what the document gives its root element, with
    // the fonts, the zoom and the color scheme that it has before any rule.
    const ComputedStyle& parent_style;
    // That of the nearest ancestor with a box.
    const ComputedStyle& layout_parent_style;
    // The element's own, if this is for a highlight of it. The other two are
    // then the style of the same highlight in the element's parent.
    const ComputedStyle* originating_style = nullptr;
    // What the element has already, to work out another value by it: as
    // CreateNewClonedStyle(). Null to make a new style.
    const ComputedStyle* base_style = nullptr;
    // Null for the root element itself.
    const ComputedStyle* root_style = nullptr;
    CssToLengthConversionData::ViewportSize viewport_size;
    ScrollbarThickness scrollbar_thickness;
    PseudoId pseudo_id = kPseudoIdNone;
    ComputedStyleBuilder::ShadowBoundary shadow_boundary =
        ComputedStyleBuilder::ShadowBoundary::kNone;
    bool is_root_element = false;
    bool quirks_mode = false;
    // Whether the user prefers dark colors.
    bool prefers_dark = false;
    SystemTheme system_theme = SystemTheme::kWindows11;
    // Null for a document that registers no custom property.
    const PropertyRegistry* property_registry = nullptr;
    // What the document's meta element asks for.
    ColorSchemeFlags page_color_schemes = ColorSchemeFlags::kNormal;
    // What its body element asks for.
    TextLinkColors text_link_colors;
  };

  explicit StyleResolverState(const Options& options);
  StyleResolverState(const StyleResolverState&) = delete;
  StyleResolverState& operator=(const StyleResolverState&) = delete;
  ~StyleResolverState();

  const bindings::RuntimeFeatureSet& features() const {
    return options_.features;
  }
  fonts::FontCache& font_cache() const { return options_.font_cache; }
  fonts::FontSelector* font_selector() const { return options_.font_selector; }
  const ElementContext& element() const { return options_.element; }
  AnchorEvaluator* anchor_evaluator() const {
    return options_.anchor_evaluator;
  }
  const ComputedStyle& initial_style() const { return options_.initial_style; }
  const ComputedStyle& parent_style() const { return options_.parent_style; }
  const ComputedStyle& layout_parent_style() const {
    return options_.layout_parent_style;
  }
  const ComputedStyle* originating_style() const {
    return options_.originating_style;
  }
  // RootElementStyle(): null for all that counts as the root element.
  const ComputedStyle* root_style() const {
    return is_root_element() ? nullptr : options_.root_style;
  }
  PseudoId pseudo_id() const { return options_.pseudo_id; }
  bool is_for_pseudo_element() const { return pseudo_id() != kPseudoIdNone; }
  bool is_for_highlight() const {
    return IsHighlightPseudoElement(pseudo_id());
  }
  // Of the document, which a pseudo-element of it is no root of.
  bool is_root_element() const { return options_.is_root_element; }
  bool quirks_mode() const { return options_.quirks_mode; }
  bool prefers_dark() const { return options_.prefers_dark; }
  SystemTheme system_theme() const { return options_.system_theme; }
  ColorSchemeFlags page_color_schemes() const {
    return options_.page_color_schemes;
  }
  const TextLinkColors& text_link_colors() const {
    return options_.text_link_colors;
  }

  // That of the custom property, or null if it is not registered.
  const PropertyRegistration* Registration(std::u16string_view name) const;

  // Whether `unset` inherits: a highlight inherits every property.
  bool IsInheritedForUnset(const CssProperty& property) const {
    return property.IsInherited() || is_for_highlight();
  }

  ComputedStyleBuilder& builder() { return builder_; }
  const ComputedStyleBuilder& builder() const { return builder_; }
  FontBuilder& font_builder() { return font_builder_; }

  // ComputedStyleBuilder::InteractivityIsInherited(): whether the parent's
  // `interactivity` stands, as the cascade gave the element none of its own.
  bool InteractivityIsInherited() const { return interactivity_is_inherited_; }
  void SetInteractivityIsInherited(bool is_inherited) {
    interactivity_is_inherited_ = is_inherited;
  }

  // For every length but those of the font and the zoom itself.
  const CssToLengthConversionData& LengthConversionData();
  // For font-size, whose em is the parent's.
  CssToLengthConversionData FontSizeConversionData();
  // For a length that counts in CSS pixels, whatever the zoom.
  CssToLengthConversionData UnzoomedLengthConversionData();
  // What the conversions so far went by.
  CssToLengthConversionData::Flags length_conversion_flags() const {
    return length_conversion_flags_;
  }
  void InvalidateLengthConversionData() { conversion_data_.reset(); }
  // The tree of the sheet that the value to convert next is from, or null for
  // none.
  void SetValueTree(const Node* tree);
  // The tree of the sheet that has the animation-name, which is where its
  // names are looked up first, or null for none and for one that is inherited.
  const Node* animation_name_tree() const { return animation_name_tree_; }
  void SetAnimationNameTree(const Node* tree) { animation_name_tree_ = tree; }

  // Whether a registered custom property had an invalid value where its syntax
  // has no place for one.
  bool HasUnsupportedGuaranteedInvalid() const {
    return has_unsupported_guaranteed_invalid_;
  }
  void SetHasUnsupportedGuaranteedInvalid() {
    has_unsupported_guaranteed_invalid_ = true;
  }

  // These change what other properties go by. The writing mode and
  // `text-orientation` give the fonts their orientation too.
  void SetZoom(float zoom);
  void SetWritingMode(WritingMode writing_mode);
  void SetPositionAnchor(StyleKeywordOrName position_anchor);
  void SetPositionArea(PositionArea position_area);
  void SetTextOrientation(ETextOrientation text_orientation);

  // To call before a second cascade sets every property once more: nothing goes
  // by what the first one left for others, such as the line-height for lh.
  void BeginSecondCascade();

  // To call once every property of the font is set, and then line-height.
  void UpdateFont();
  void UpdateLineHeight();

  // StyleResolver::ApplyAnchorData(): to call once every property is set.
  void ApplyAnchorData();

  // Narrows the viewport by the scrollbars that the root element's style always
  // shows.
  void SubtractScrollbarsFromViewport();

  // The color, image or other value of the two that the element's color scheme
  // picks, or `value` if that is no light-dark().
  const CssValue& ResolveLightDarkPair(const CssValue& value) const;

 private:
  CssToLengthConversionData UnzoomedLengthConversionData(
      const FontSizeStyle& font);

  const Options options_;
  CssToLengthConversionData::ViewportSize viewport_size_;
  ComputedStyleBuilder builder_;
  FontBuilder font_builder_;
  bool interactivity_is_inherited_ = true;
  CssToLengthConversionData::Flags length_conversion_flags_ = 0;
  // Whether lh can go by the element's own line-height.
  bool has_line_height_ = false;
  bool has_unsupported_guaranteed_invalid_ = false;
  const Node* value_tree_ = nullptr;
  const Node* animation_name_tree_ = nullptr;
  std::optional<CssToLengthConversionData> conversion_data_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_RESOLVER_STATE_H_
