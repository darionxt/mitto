// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2013 Apple Inc. All rights
// reserved.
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
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the fields of a style say together, and the getters that Blink writes
// itself over a field. Both a style and the builder of one have them.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.h
// Upstream: third_party/blink/renderer/core/style/computed_style.cc
// Upstream: third_party/blink/renderer/core/style/fill_layer.h
// Upstream: third_party/blink/renderer/core/style/nine_piece_image.h
// Upstream: third_party/blink/renderer/platform/transforms/transform_operation.h
// Upstream: third_party/blink/renderer/platform/transforms/transform_operations.h

#ifndef MITTO_STYLE_COMPUTED_STYLE_GETTERS_H_
#define MITTO_STYLE_COMPUTED_STYLE_GETTERS_H_

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "mitto/css/color.h"
#include "mitto/css/computed_style_base.h"
#include "mitto/css/css_property_id.h"
#include "mitto/fonts/font_baseline.h"
#include "mitto/fonts/font_height.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/style/font_size_style.h"
#include "mitto/style/style_alignment_data.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_grid_types.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/style/writing_mode_utils.h"
#include "third_party/icu/source/common/unicode/umachine.h"

namespace mitto::text {
class TextOffsetMap;
}  // namespace mitto::text

namespace mitto {

class ComputedStyleGetters : public ComputedStyleBase {
 public:
  // Display.
  bool IsDisplayBlockContainer() const;
  bool IsDisplayInlineType() const {
    return IsAtomicInlineDisplayType() || IsNonAtomicInlineDisplayType();
  }
  bool IsAtomicInlineDisplayType() const;
  bool IsNonAtomicInlineDisplayType() const;
  bool IsDisplayListItem() const;
  bool IsDisplayTable() const;
  // Whether the box is a table or a part of one.
  bool IsDisplayTableType() const;
  bool IsDisplayFlex() const;
  bool IsDisplayWebkitBox() const;
  bool IsDisplayGrid() const;
  bool IsDisplayGridLanes() const;
  bool IsDisplayMath() const;
  bool IsDisplayLayoutCustom() const;
  // Whether a child's display computes to the block-level value that stands for
  // it, or to the inline-level one.
  bool BlockifiesChildren() const;
  bool InlinifiesChildren() const;

  // Position.

  // What the box takes, as a table's columns do not stick.
  EPosition GetPosition() const;
  // The computed value, with the sticky of such a column.
  EPosition ComputedPosition() const { return PositionInternal(); }
  bool HasOutOfFlowPosition() const {
    const EPosition position = GetPosition();
    return position == EPosition::kAbsolute || position == EPosition::kFixed;
  }
  bool HasStickyConstrainedPosition() const {
    return GetPosition() == EPosition::kSticky &&
           (!Top().IsAuto() || !Left().IsAuto() || !Right().IsAuto() ||
            !Bottom().IsAuto());
  }
  bool IsFloating() const { return Floating() != EFloat::kNone; }
  bool HasClear() const { return Clear() != EClear::kNone; }
  // The sides that float and clear name, where inline-start and inline-end
  // take the direction of the containing block.
  using ComputedStyleBase::Clear;
  using ComputedStyleBase::Floating;
  using ComputedStyleBase::GetTextAlign;
  EFloat Floating(TextDirection container) const;
  EClear Clear(TextDirection container) const;
  // The index that stacking takes, 0 where z-index does not apply.
  int EffectiveZIndex() const { return AllowsZIndex() ? ZIndex() : 0; }

  // The widths of the borders that there are, 0 beside a style of none or
  // hidden. SpecifiedBorderTopWidth() and its like give the computed values.
  int BorderTopWidth() const;
  int BorderRightWidth() const;
  int BorderBottomWidth() const;
  int BorderLeftWidth() const;
  bool HasBorder() const {
    return BorderTopWidth() || BorderRightWidth() || BorderBottomWidth() ||
           BorderLeftWidth();
  }

  // Whether the box has something to paint under its content.
  bool HasBoxDecorationBackground() const;
  bool HasBackground() const;
  // Whether its text has a decoration line. Blink also counts those that its
  // ancestors apply to it, which no style here carries yet.
  bool HasAppliedTextDecorations() const {
    return GetTextDecorationLine() != TextDecorationLine::kNone;
  }
  bool HasTextCombine() const { return TextCombine() != ETextCombine::kNone; }
  // Whether outline asks for one. HasPaintedOutline() says whether it shows.
  bool HasOutline() const {
    return OutlineWidth() > 0 ? OutlineStyle() > EBorderStyle::kHidden
                              : OutlineStyleIsAuto();
  }

  // Sizes along the lines of the box, which are its widths, and across them.
  WritingDirectionMode GetWritingDirection() const {
    return {GetWritingMode(), Direction()};
  }
  const Length& LogicalWidth() const {
    return IsHorizontalWritingMode() ? Width() : Height();
  }
  const Length& LogicalHeight() const {
    return IsHorizontalWritingMode() ? Height() : Width();
  }
  const Length& LogicalMinWidth() const {
    return IsHorizontalWritingMode() ? MinWidth() : MinHeight();
  }
  const Length& LogicalMinHeight() const {
    return IsHorizontalWritingMode() ? MinHeight() : MinWidth();
  }
  const Length& LogicalMaxWidth() const {
    return IsHorizontalWritingMode() ? MaxWidth() : MaxHeight();
  }
  const Length& LogicalMaxHeight() const {
    return IsHorizontalWritingMode() ? MaxHeight() : MaxWidth();
  }

  // The sides of the box by its own writing mode. The margins take that of the
  // box's container.
  PhysicalToLogical<const Length&> LogicalMargins(
      WritingDirectionMode container) const {
    return {container, MarginTop(), MarginRight(), MarginBottom(),
            MarginLeft()};
  }
  PhysicalToLogical<const Length&> LogicalMargins() const {
    return LogicalMargins(GetWritingDirection());
  }
  // Whether a margin is one that the user agent's style sheet gives for quirks
  // mode, which collapses away at the edge of a cell or the body.
  bool HasMarginBlockStartQuirk() const {
    return MayHaveMargin() && LogicalMargins().BlockStart().Quirk();
  }
  bool HasMarginBlockEndQuirk() const {
    return MayHaveMargin() && LogicalMargins().BlockEnd().Quirk();
  }
  PhysicalToLogical<const Length&> LogicalPaddings() const {
    return {GetWritingDirection(), PaddingTop(), PaddingRight(),
            PaddingBottom(), PaddingLeft()};
  }
  PhysicalToLogical<int> LogicalBorderWidths() const {
    return {GetWritingDirection(), BorderTopWidth(), BorderRightWidth(),
            BorderBottomWidth(), BorderLeftWidth()};
  }

  // Whether the borders look the same as another style's. Their colors, which
  // Blink compares too, are for painting alone.
  bool BorderVisuallyEqual(const ComputedStyleGetters& other) const;
  // The style that a border has where it collapses with others.
  static EBorderStyle CollapsedBorderStyle(EBorderStyle style);

  // Whether a table takes the widths of its columns from its first row and its
  // columns alone, which an automatic width of its own does not let it.
  bool IsFixedTableLayout() const;

  bool HasPerspective() const { return Perspective() >= 0; }
  float UsedPerspective() const {
    DCHECK(HasPerspective());
    return std::max(1.0f, Perspective());
  }

  // Transforms, of transform, translate, rotate, scale and a motion path.
  bool HasTransformOperations() const { return !Transform().empty(); }
  bool Has3DTransformOperation() const;
  bool HasOffset() const {
    return (!OffsetPosition().X().IsAuto() && !OffsetPosition().X().IsNone()) ||
           OffsetPath();
  }
  bool HasCurrentTransformRelatedAnimation() const {
    return HasCurrentTransformAnimation() || HasCurrentScaleAnimation() ||
           HasCurrentRotateAnimation() || HasCurrentTranslateAnimation();
  }
  bool HasTransform() const {
    return HasTransformOperations() || HasOffset() ||
           HasCurrentTransformRelatedAnimation() || Translate() || Rotate() ||
           Scale();
  }
  // Whether will-change names a property of a transform, a motion path
  // included.
  bool HasWillChangeAnyTransformProperty() const;
  bool HasWillChangeProperty(CssPropertyId id) const;

  // Effects that paint the box and what is in it as one.
  bool HasOpacity() const { return Opacity() < 1.0f; }
  bool HasFilter() const { return !Filter().empty(); }
  bool HasBackdropFilter() const { return !BackdropFilter().empty(); }
  bool HasIsolation() const { return Isolation() != EIsolation::kAuto; }
  bool HasBlendMode() const { return GetBlendMode() != BlendMode::kNormal; }
  bool HasMask() const;
  bool HasBoxReflect() const { return BoxReflect(); }
  // Returns |true| if opacity should be considered to have non-initial value
  // for the purpose of creating stacking contexts.
  bool HasNonInitialOpacity() const {
    return HasOpacity() || HasCurrentOpacityAnimation() ||
           HasWillChangeProperty(CssPropertyId::kOpacity);
  }
  // Returns |true| if filter should be considered to have non-initial value
  // for the purposes of containing blocks.
  bool HasNonInitialFilter() const {
    return HasFilter() || HasWillChangeProperty(CssPropertyId::kFilter);
  }
  // Returns |true| if backdrop-filter should be considered to have non-initial
  // value for the purposes of containing blocks.
  bool HasNonInitialBackdropFilter() const {
    return HasBackdropFilter() ||
           HasWillChangeProperty(CssPropertyId::kBackdropFilter);
  }
  // Returns whether this style contains any grouping property as defined by
  // https://drafts.csswg.org/css-transforms-2/#grouping-property-values.
  //
  // |has_box_reflection| is a parameter instead of checking |BoxReflect()|
  // because box reflection styles only apply for some objects.
  bool HasGroupingProperty(bool has_box_reflection) const;
  // This is the subset of grouping properties (see: |HasGroupingProperty|) that
  // also create stacking contexts.
  bool HasStackingGroupingProperty(bool has_box_reflection) const;
  ETransformStyle3D UsedTransformStyle3D() const {
    if (TransformStyle3D() == ETransformStyle3D::kFlat) {
      return ETransformStyle3D::kFlat;
    }
    // Even if the user specified transform-style: preserves-3d (which is
    // non-default), it could be overridden by a number of other properties.
    return HasGroupingPropertyForUsedTransformStyle3D()
               ? ETransformStyle3D::kFlat
               : ETransformStyle3D::kPreserve3d;
  }
  bool Preserves3D() const {
    return UsedTransformStyle3D() != ETransformStyle3D::kFlat;
  }
  // Grouping requires creating a flattened representation of the descendant
  // elements before they can be applied, and therefore force the element to
  // have a used style of flat for preserve-3d.
  bool HasGroupingPropertyForUsedTransformStyle3D() const;
  // Return true if any transform related property (currently
  // transform/motionPath, transformStyle3D, perspective, or
  // will-change:transform) indicates that we are transforming.
  // will-change:transform should result in the same rendering behavior as
  // having a transform, including the creation of a containing block for fixed
  // position descendants.
  bool HasTransformRelatedProperty() const {
    return HasTransform() || Preserves3D() || HasPerspective() ||
           HasWillChangeAnyTransformProperty();
  }
  enum ApplyTransformOrigin {
    kIncludeTransformOrigin,
    kExcludeTransformOrigin
  };
  enum ApplyMotionPath { kIncludeMotionPath, kExcludeMotionPath };
  enum ApplyIndependentTransformProperties {
    kIncludeIndependentTransformProperties,
    kExcludeIndependentTransformProperties
  };
  enum ApplyTransformOperations {
    kIncludeTransformOperations,
    kExcludeTransformOperations
  };
  // Whether transform-origin changes the transform: not of translations alone.
  bool RequireTransformOrigin(ApplyTransformOrigin apply_origin,
                              ApplyMotionPath apply_motion_path) const;
  enum class TransformBoxContext {
    kLayoutBox,  // For elements with an associated CSS layout box.
    kSvg,        // For SVG elements without an associated CSS layout box.
  };
  ETransformBox UsedTransformBox(TransformBoxContext box_context) const;

  // Stacking.
  // A stacking context is painted atomically and defines a stacking order,
  // whereas a containing stacking context defines in which order the stacking
  // contexts below are painted. This does not consider paint or layout
  // containment, since it depends on the type of layout object created. Blink
  // keeps it as a flag derived from
  // CalculateIsStackingContextWithoutContainment(); here each read works it
  // out.
  bool IsStackingContextWithoutContainment() const;
  bool ShouldCompositeForCurrentAnimations() const {
    return HasCurrentOpacityAnimation() ||
           HasCurrentTransformRelatedAnimation() ||
           HasCurrentFilterAnimation() || HasCurrentBackdropFilterAnimation() ||
           HasCurrentClipPathAnimation();
  }

  // Overflow.
  bool IsScrollContainer() const {
    return IsScrollable(OverflowX()) || IsScrollable(OverflowY());
  }
  EOverflow OverflowInlineDirection() const {
    return IsHorizontalWritingMode() ? OverflowX() : OverflowY();
  }
  EOverflow OverflowBlockDirection() const {
    return IsHorizontalWritingMode() ? OverflowY() : OverflowX();
  }
  bool IsOverflowValueScrollableInline() const {
    return IsScrollable(OverflowInlineDirection());
  }
  bool IsOverflowValueScrollableBlock() const {
    return IsScrollable(OverflowBlockDirection());
  }
  bool IsOverflowValueScrollableX() const { return IsScrollable(OverflowX()); }
  bool IsOverflowValueScrollableY() const { return IsScrollable(OverflowY()); }
  bool IsOverflowVisibleAlongBothAxes() const {
    return OverflowX() == EOverflow::kVisible &&
           OverflowY() == EOverflow::kVisible;
  }
  // Whether the user can scroll along the axis, as scroll and auto let them.
  static bool ScrollsOverflow(EOverflow overflow) {
    return overflow == EOverflow::kScroll || overflow == EOverflow::kAuto ||
           overflow == EOverflow::kOverlay;
  }
  bool ScrollsOverflowX() const { return ScrollsOverflow(OverflowX()); }
  bool ScrollsOverflowY() const { return ScrollsOverflow(OverflowY()); }

  // Focus.

  // Whether the element is inert, by the HTML Standard's rules or by an
  // `interactivity: inert` that it has or inherits.
  bool IsInert() const { return IsHTMLInert() || IsCSSInert(); }
  // The user-modify that an element of the style has: an inert one is
  // read-only.
  EUserModify UsedUserModify() const {
    return IsInert() ? EUserModify::kReadOnly : UserModify();
  }
  // The user-select that an element of the style has: of an inert one nothing
  // can be selected.
  EUserSelect UsedUserSelect() const {
    return IsInert() ? EUserSelect::kNone : UserSelect();
  }
  // Whether the user can select what a box of the style shows.
  bool IsSelectable() const {
    return !IsInert() && !(UserSelect() == EUserSelect::kNone &&
                           UserModify() == EUserModify::kReadOnly);
  }
  // Whether an element of the style can have the focus: Blink's rule, by
  // which `visibility: hidden` keeps the focus away too.
  bool IsFocusable() const {
    return !IsEnsuredInDisplayNone() && !IsInert() &&
           Visibility() == EVisibility::kVisible &&
           Display() != EDisplay::kContents;
  }

  // Scrollbars.
  bool UsesStandardScrollbarStyle() const {
    return ScrollbarWidth() != EScrollbarWidth::kAuto || ScrollbarColor();
  }
  // Whether ::-webkit-scrollbar gives an element of the style its scrollbars.
  bool HasCustomScrollbarStyle() const {
    return HasPseudoElementStyle(kPseudoIdScrollbar) &&
           !UsesStandardScrollbarStyle();
  }
  bool IsScrollbarGutterAuto() const {
    return ScrollbarGutter() == kScrollbarGutterAuto;
  }
  bool IsScrollbarGutterBothEdges() const {
    return ScrollbarGutter() & kScrollbarGutterBothEdges;
  }
  // Whether the scrollbar that scrolls up and down is on the left.
  bool ShouldPlaceVerticalScrollbarOnLeft() const {
    return Direction() == TextDirection::kRtl && IsHorizontalWritingMode();
  }
  // Whether `resize` lets the box be resized, which a pseudo-element's style
  // never does.
  bool HasResize() const {
    return StyleType() == kPseudoIdNone && Resize() != EResize::kNone;
  }

  // Interaction. An element that is inert takes no pointer events.
  EPointerEvents UsedPointerEvents() const {
    if (IsInert()) {
      return EPointerEvents::kNone;
    }
    return PointerEvents();
  }
  bool VisibleToHitTesting() const {
    return Visibility() == EVisibility::kVisible &&
           UsedPointerEvents() != EPointerEvents::kNone;
  }

  DefaultAnchorData GetDefaultAnchorData() const {
    return DefaultAnchorData(PositionAnchor(), GetPositionArea());
  }
  // Whether only layout can tell the style, as an anchor places the box.
  bool HasAnchorFunctionsWithoutEvaluator() const {
    return HasAnchorFunctions() && !HasAnchorEvaluator();
  }
  // Whether the box takes an anchor that it has without a name.
  bool MayUseImplicitAnchor() const {
    return GetDefaultAnchorData().GetType() == DefaultAnchorData::Type::kAuto &&
           HasOutOfFlowPosition() &&
           (HasAnchorFunctions() ||
            AlignSelf().GetComputedPosition() == ItemPosition::kAnchorCenter ||
            JustifySelf().GetComputedPosition() == ItemPosition::kAnchorCenter);
  }
  // Whether layout has a part in the styles of the element or of what is in it.
  bool IsInterleavingRoot() const {
    return !IsEnsuredInDisplayNone() &&
           (IsContainerForSizeContainerQueries() || GetPositionTryFallbacks() ||
            HasAnchorFunctions());
  }

  // Alignment. The value of align-self or justify-self where the parent's
  // align-items or justify-items stands in for auto, and `normal` for the
  // values that each kind of layout gives a meaning of its own.
  StyleSelfAlignmentData ResolvedAlignSelf(
      const StyleSelfAlignmentData& normal,
      const ComputedStyleGetters* parent_style = nullptr) const;
  StyleSelfAlignmentData ResolvedJustifySelf(
      const StyleSelfAlignmentData& normal,
      const ComputedStyleGetters* parent_style = nullptr) const;

  // Flexible boxes. A -webkit-box takes box-orient, box-direction and box-flex
  // for what flex-direction, flex-wrap, flex-grow and flex-shrink give the
  // others, and never wraps.
  bool IsDeprecatedFlexbox() const {
    return Display() == EDisplay::kWebkitBox ||
           Display() == EDisplay::kWebkitInlineBox;
  }
  bool ResolvedIsColumnFlexDirection() const {
    if (IsDeprecatedFlexbox()) {
      return BoxOrient() == EBoxOrient::kVertical;
    }
    return FlexDirection() == EFlexDirection::kColumn ||
           FlexDirection() == EFlexDirection::kColumnReverse;
  }
  bool ResolvedIsReverseFlexDirection() const {
    if (IsDeprecatedFlexbox()) {
      return BoxDirection() == EBoxDirection::kReverse;
    }
    return FlexDirection() == EFlexDirection::kRowReverse ||
           FlexDirection() == EFlexDirection::kColumnReverse;
  }
  bool ResolvedIsFlexWrapReverse() const {
    if (IsDeprecatedFlexbox()) {
      return false;
    }
    return FlexWrap().GetWrapMode() == FlexWrapMode::kWrapReverse;
  }
  bool ResolvedIsFlexNowrap() const {
    if (IsDeprecatedFlexbox()) {
      return true;
    }
    return FlexWrap().GetWrapMode() == FlexWrapMode::kNowrap;
  }
  // The number of lines that `flex-wrap: balance` breaks the items into at
  // least, or none where the items are not balanced.
  std::optional<uint32_t> ResolvedFlexLineCount() const {
    if (IsDeprecatedFlexbox() || !FlexWrap().IsBalanced()) {
      return std::nullopt;
    }
    return FlexLineCount();
  }
  // The flex factors of an item of the box whose style is `box_style`.
  float ResolvedFlexGrow(const ComputedStyleGetters& box_style) const {
    if (box_style.IsDeprecatedFlexbox()) {
      return BoxFlex() > 0 ? BoxFlex() : 0.0f;
    }
    return FlexGrow();
  }
  float ResolvedFlexShrink(const ComputedStyleGetters& box_style) const {
    if (box_style.IsDeprecatedFlexbox()) {
      return BoxFlex() > 0 ? BoxFlex() : 0.0f;
    }
    return FlexShrink();
  }

  // Whether -webkit-line-clamp clamps the lines in it, which takes the
  // `display` of the old flexible boxes.
  bool HasLineClamp() const {
    return IsSpecifiedDisplayWebkitBox() && WebkitLineClamp();
  }
  // Whether it asks for columns, and so for a multi-column container.
  bool SpecifiesColumns() const {
    return !HasAutoColumnCount() || !HasAutoColumnWidth() ||
           !HasAutoColumnHeight();
  }

  // The box that the ratio of aspect-ratio is of.
  EBoxSizing BoxSizingForAspectRatio() const {
    return AspectRatio().GetType() == EAspectRatioType::kRatio
               ? BoxSizing()
               : EBoxSizing::kContentBox;
  }

  // Whether container queries may ask for the size of the box.
  bool IsContainerForSizeContainerQueries() const {
    return (ContainerType() & kContainerTypeSize) &&
           StyleType() == kPseudoIdNone;
  }
  // The same for whether it is stuck, snapped, scrollable or scrolled.
  bool IsContainerForScrollStateContainerQueries() const {
    return (ContainerType() & kContainerTypeScrollState) &&
           StyleType() == kPseudoIdNone;
  }
  // The same for the fallback of `position-try-fallbacks` that it is at.
  bool IsContainerForAnchoredContainerQueries() const {
    return (ContainerType() & kContainerTypeAnchored) &&
           StyleType() == kPseudoIdNone;
  }

  // The size that contain-intrinsic-size gives the content of a box whose size
  // does not come from it.
  const StyleIntrinsicLength& ContainIntrinsicInlineSize() const {
    return IsHorizontalWritingMode() ? ContainIntrinsicWidth()
                                     : ContainIntrinsicHeight();
  }
  const StyleIntrinsicLength& ContainIntrinsicBlockSize() const {
    return IsHorizontalWritingMode() ? ContainIntrinsicHeight()
                                     : ContainIntrinsicWidth();
  }
  // The same as layout has it: with `auto` in any case for the scope of a view
  // transition, whose size stays while the callback runs.
  StyleIntrinsicLength EffectiveContainIntrinsicInlineSize() const;
  StyleIntrinsicLength EffectiveContainIntrinsicBlockSize() const;

  // The containment of contain and of what implies some of it, such as
  // container-type and content-visibility, in bits of Containment.
  unsigned EffectiveContainment() const;
  bool ContainsLayout() const {
    return EffectiveContainment() & kContainsLayout;
  }
  bool ContainsStyle() const { return EffectiveContainment() & kContainsStyle; }
  bool ContainsPaint() const { return EffectiveContainment() & kContainsPaint; }
  bool ContainsInlineSize() const {
    return EffectiveContainment() & kContainsInlineSize;
  }
  bool ContainsBlockSize() const {
    return EffectiveContainment() & kContainsBlockSize;
  }
  bool ContainsSize() const {
    return (EffectiveContainment() & kContainsSize) == kContainsSize;
  }
  // Whether an <html> or <body> of the style has any containment that its box
  // takes, so that the viewport gets nothing from the body.
  bool ShouldApplyAnyContainment() const;

  // Painting.

  // The layers of background and of mask. Both have one at least.
  const FillLayers& BackgroundLayers() const { return BackgroundInternal(); }
  const FillLayers& MaskLayers() const { return MaskInternal(); }
  const NinePieceImage& MaskBoxImage() const { return MaskBoxImageInternal(); }
  // Null for none.
  const StyleImage* BorderImageSource() const {
    return BorderImage().GetImage();
  }
  const StyleImage* MaskBoxImageSource() const {
    return MaskBoxImage().GetImage();
  }
  const CssValue* ClipPath() const { return ClipPathInternal(); }
  // Null for normal.
  const ContentData* Content() const { return ContentInternal(); }
  // The images that come before Cursor(), or null.
  const CursorList* Cursors() const { return CursorDataInternal(); }
  const ShapeValue* ShapeOutside() const { return ShapeOutsideInternal(); }

  // Text.
  bool IsHorizontalWritingMode() const {
    return mitto::IsHorizontalWritingMode(GetWritingMode());
  }
  bool IsFlippedLinesWritingMode() const {
    return mitto::IsFlippedLinesWritingMode(GetWritingMode());
  }
  const StyleFontDescription& GetFontDescription() const {
    return GetFont()->GetFontDescription();
  }
  bool ShouldPreserveWhiteSpaces() const {
    return mitto::ShouldPreserveWhiteSpaces(GetWhiteSpaceCollapse());
  }
  bool ShouldCollapseWhiteSpaces() const {
    return mitto::ShouldCollapseWhiteSpaces(GetWhiteSpaceCollapse());
  }
  bool ShouldPreserveBreaks() const {
    return mitto::ShouldPreserveBreaks(GetWhiteSpaceCollapse());
  }
  bool IsCollapsibleWhiteSpace(char16_t character) const {
    switch (character) {
      case ' ':
      case '\t':
        return ShouldCollapseWhiteSpaces();
      case '\n':
        return !ShouldPreserveBreaks();
      default:
        return false;
    }
  }
  bool ShouldTextBoxTrimStart() const {
    const ETextBoxTrim text_box_trim = TextBoxTrim();
    return text_box_trim == ETextBoxTrim::kTrimStart ||
           text_box_trim == ETextBoxTrim::kTrimBoth;
  }
  bool ShouldTextBoxTrimEnd() const {
    const ETextBoxTrim text_box_trim = TextBoxTrim();
    return text_box_trim == ETextBoxTrim::kTrimEnd ||
           text_box_trim == ETextBoxTrim::kTrimBoth;
  }
  bool ShouldBreakOnlyAfterWhiteSpace() const {
    return (ShouldPreserveWhiteSpaces() && ShouldWrapLine()) ||
           GetLineBreak() == LineBreak::kAfterWhiteSpace;
  }
  bool ShouldBreakSpaces() const {
    return GetWhiteSpaceCollapse() == WhiteSpaceCollapse::kBreakSpaces;
  }
  bool ShouldWrapLine() const {
    return GetTextWrapMode() == TextWrapMode::kWrap;
  }
  bool NeedsTrailingSpace() const {
    return ShouldBreakOnlyAfterWhiteSpace() && ShouldWrapLine();
  }
  // The text that text-transform makes of `text`, which comes after
  // `previous_character`. `offset_map`, which is empty before, gets an entry
  // for each change of the text's length.
  std::u16string ApplyTextTransform(std::u16string_view text,
                                    UChar32 previous_character,
                                    text::TextOffsetMap* offset_map) const;
  // The text that ends a line that breaks inside a word.
  std::u16string HyphenString() const;
  // text-align, or for the last line of a paragraph what text-align-last makes
  // of it.
  ETextAlign GetTextAlign(bool is_last_line) const;
  bool IsTextIndentEachLine() const {
    return static_cast<unsigned>(GetTextIndentFlags()) &
           static_cast<unsigned>(TextIndentFlags::kEachLine);
  }
  bool IsTextIndentHanging() const {
    return static_cast<unsigned>(GetTextIndentFlags()) &
           static_cast<unsigned>(TextIndentFlags::kHanging);
  }
  // The baseline that the text of the box aligns its glyphs to.
  FontBaseline GetFontBaseline() const;
  // How far the font of its text reaches above and below that baseline.
  FontHeight GetFontHeight() const;
  // An em, which font-size-adjust does not change, unlike the size of the
  // glyphs that the font's own description has.
  float ComputedFontSize() const;
  LayoutUnit ComputedFontSizeAsFixed() const;
  // The computed font-size in whole pixels, which ruby annotations go by.
  int FontSize() const;
  // The used value of line-height.
  LayoutUnit ComputedLineHeightAsFixed() const;
  // What the units of the font and of the line go by.
  FontSizeStyle GetFontSizeStyle() const;
  EVerticalAlign VerticalAlign() const {
    return static_cast<EVerticalAlign>(VerticalAlignInternal());
  }
  // The mark, where filled or open alone stands for a dot in horizontal text
  // and for a sesame in vertical text.
  TextEmphasisMark GetTextEmphasisMark() const;
  // The side of the line that the marks are on.
  LineLogicalSide GetTextEmphasisLineLogicalSide() const;

  // The decorating lines of the text in the box, of its own and of the boxes
  // around it, which BaseTextDecorationData() has.
  // https://drafts.csswg.org/css-text-decor-3/#decorating-box
  TextDecorationLine TextDecorationsInEffect() const {
    return GetTextDecorationLine() | BaseTextDecorationData();
  }
  // Those that go on to the boxes in this one.
  TextDecorationLine AppliedTextDecorationData() const {
    return Display() == EDisplay::kContents ? BaseTextDecorationData()
                                            : TextDecorationsInEffect();
  }

  GridAutoFlow GetGridAutoFlow() const { return GridAutoFlowInternal(); }

  // Grids, as Blink's names say.
  bool IsGridAutoFlowDirectionRow() const {
    return GridAutoFlowInternal() == kAutoFlowRow ||
           GridAutoFlowInternal() == kAutoFlowRowDense;
  }
  bool IsGridAutoFlowDirectionColumn() const {
    return GridAutoFlowInternal() == kAutoFlowColumn ||
           GridAutoFlowInternal() == kAutoFlowColumnDense;
  }
  bool IsGridAutoFlowAlgorithmSparse() const {
    return GridAutoFlowInternal() == kAutoFlowRow ||
           GridAutoFlowInternal() == kAutoFlowColumn;
  }
  bool IsGridAutoFlowAlgorithmDense() const {
    return GridAutoFlowInternal() == kAutoFlowRowDense ||
           GridAutoFlowInternal() == kAutoFlowColumnDense;
  }
  // grid-template-columns and grid-template-rows, an empty list for none.
  static const ComputedGridTrackList& ComputedGridTemplate(
      const ComputedGridTrackList* template_tracks);
  const ComputedGridTrackList& GridTemplateColumns() const {
    return ComputedGridTemplate(SpecifiedGridTemplateColumns());
  }
  const ComputedGridTrackList& GridTemplateRows() const {
    return ComputedGridTemplate(SpecifiedGridTemplateRows());
  }
  const GridTrackList& AutoTracks(
      GridTrackSizingDirection track_direction) const {
    return track_direction == kForColumns ? GridAutoColumns() : GridAutoRows();
  }
  const ComputedGridTrackList& TemplateTracks(
      GridTrackSizingDirection track_direction) const {
    return track_direction == kForColumns ? GridTemplateColumns()
                                          : GridTemplateRows();
  }
  const GridPosition& TrackStart(
      GridTrackSizingDirection track_direction) const {
    return track_direction == kForColumns ? GridColumnStart() : GridRowStart();
  }
  const GridPosition& TrackEnd(GridTrackSizingDirection track_direction) const {
    return track_direction == kForColumns ? GridColumnEnd() : GridRowEnd();
  }

  // Whether something in the style goes by the metrics of a font, which may
  // still load. Without the parts that no style here has.
  bool DependsOnFontMetrics() const;

  // Whether some rule gives the pseudo-element a style, for those that
  // PseudoIdFlags tracks.
  bool HasPseudoElementStyle(PseudoId pseudo_id) const {
    return PseudoIdFlags::FromBits(PseudoElementStylesInternal())
        .Has(pseudo_id);
  }

  // The values of currentcolor, the one of a visited link too.
  mitto::Color GetCurrentColor() const;
  mitto::Color GetInternalVisitedCurrentColor() const;
  // The color that `color` has in this style, where it waits for currentcolor.
  mitto::Color ResolvedColor(const StyleColor& color) const {
    return color.Resolve(GetCurrentColor());
  }

  // Forced colors mode, in which the colors of a page give way to those of the
  // user's contrast theme:
  // https://drafts.csswg.org/css-color-adjust-1/#forced-colors-properties
  bool ShouldForceColor(const StyleColor& color) const {
    return InForcedColorsMode() &&
           ForcedColorAdjust() == EForcedColorAdjust::kAuto &&
           !color.IsSystemColor();
  }
  // As for the text in an svg element, which keeps the color around it.
  bool ShouldPreserveParentColor() const {
    return InForcedColorsMode() &&
           ForcedColorAdjust() == EForcedColorAdjust::kPreserveParentColor;
  }
  // What stands for currentcolor in a color that is forced.
  mitto::Color GetInternalForcedCurrentColor() const;

  // Custom properties.
  const StyleInheritedVariables& InheritedVariables() const {
    return InheritedVariablesInternal();
  }
  const StyleNonInheritedVariables& NonInheritedVariables() const {
    return NonInheritedVariablesInternal();
  }
  // The tokens of a property, and the value of a registered one, which has its
  // initial value where nothing set it; null for a property that has no value.
  const CssVariableData* GetVariableData(std::u16string_view name) const;
  const CssValue* GetVariableValue(std::u16string_view name) const;
  // The names of those that are set, invalid ones too, or that have an initial
  // value, in the order of Blink's hash table of them, which a page sees.
  std::vector<std::u16string> GetVariableNames() const;

 protected:
  using ComputedStyleBase::ComputedStyleBase;
  ComputedStyleGetters(const ComputedStyleGetters&);
  ~ComputedStyleGetters();

 private:
  static bool IsScrollable(EOverflow overflow) {
    return overflow != EOverflow::kVisible && overflow != EOverflow::kClip;
  }
};

}  // namespace mitto

#endif  // MITTO_STYLE_COMPUTED_STYLE_GETTERS_H_
