// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc

#include "mitto/layout/used_lengths.h"

#include <algorithm>

#include "base/no_destructor.h"
#include "base/notreached.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/logical_property.h"

namespace mitto {

namespace {

bool IsPositionOffset(CssPropertyId property) {
  return property == CssPropertyId::kTop || property == CssPropertyId::kRight ||
         property == CssPropertyId::kBottom || property == CssPropertyId::kLeft;
}

// The room in the box beside its border, padding and scrollbars.
PhysicalSize ContentSize(const LayoutBox& box) {
  PhysicalRect rect = box.PhysicalPaddingBoxRect();
  if (box.PhysicalFragmentCount()) {
    rect.Contract(box.GetPhysicalFragment(0)->Padding());
  }
  return rect.size;
}

// LayoutBox::ContainingBlockLogicalWidthForContent().
LayoutUnit ContainingBlockInlineSize(const LayoutBox& box) {
  const LayoutBox& container = *box.ContainingBlock();
  const PhysicalSize size = box.IsOutOfFlowPositioned()
                                ? container.PhysicalPaddingBoxRect().size
                                : ContentSize(container);
  return container.Style().IsHorizontalWritingMode() ? size.width : size.height;
}

// LayoutBox::ContainingBlockLogicalHeightForRelPositioned().
LayoutUnit ContainerBlockSize(const LayoutBox& box) {
  const auto* const container = DynamicTo<LayoutBox>(box.Container());
  if (!container) {
    // The lines of an inline box, which there are none of yet.
    return LayoutUnit();
  }
  const PhysicalSize size = ContentSize(*container);
  return container->Style().IsHorizontalWritingMode() ? size.height
                                                      : size.width;
}

// LayoutBoxModelObject::ComputedPaddingOutsets().
PhysicalBoxStrut ComputedPadding(const LayoutBox& box) {
  const ComputedStyle& style = box.Style();
  const LayoutUnit percentage_size =
      style.PaddingTop().HasPercent() || style.PaddingRight().HasPercent() ||
              style.PaddingBottom().HasPercent() ||
              style.PaddingLeft().HasPercent()
          ? ContainingBlockInlineSize(box)
          : LayoutUnit();
  return {MinimumValueForLength(style.PaddingTop(), percentage_size),
          MinimumValueForLength(style.PaddingRight(), percentage_size),
          MinimumValueForLength(style.PaddingBottom(), percentage_size),
          MinimumValueForLength(style.PaddingLeft(), percentage_size)};
}

// LayoutBox::MarginOutsets().
PhysicalBoxStrut Margins(const LayoutBox& box) {
  return box.PhysicalFragmentCount() ? box.GetPhysicalFragment(0)->Margins()
                                     : PhysicalBoxStrut();
}

// ComputedStyleUtils::UsedBoxSize().
PhysicalSize UsedBoxSize(const LayoutBox& box) {
  if (box.Style().BoxSizing() == EBoxSizing::kBorderBox) {
    return box.StitchedSize();
  }
  // For "content-box", use the "computed" padding, instead of the "used".
  // This is important for a <table> with collapsed borders to round-trip.
  const PhysicalSize size = box.PhysicalPaddingBoxRect().size;
  const PhysicalBoxStrut padding = ComputedPadding(box);
  return PhysicalSize(size.width - padding.HorizontalSum(),
                      size.height - padding.VerticalSum());
}

// The offset, margin or padding of one side, or null for another property.
const Length* PhysicalLength(const ComputedStyle& style,
                             CssPropertyId property) {
  switch (property) {
    case CssPropertyId::kTop:
      return &style.Top();
    case CssPropertyId::kRight:
      return &style.Right();
    case CssPropertyId::kBottom:
      return &style.Bottom();
    case CssPropertyId::kLeft:
      return &style.Left();
    case CssPropertyId::kMarginTop:
      return &style.MarginTop();
    case CssPropertyId::kMarginRight:
      return &style.MarginRight();
    case CssPropertyId::kMarginBottom:
      return &style.MarginBottom();
    case CssPropertyId::kMarginLeft:
      return &style.MarginLeft();
    case CssPropertyId::kPaddingTop:
      return &style.PaddingTop();
    case CssPropertyId::kPaddingRight:
      return &style.PaddingRight();
    case CssPropertyId::kPaddingBottom:
      return &style.PaddingBottom();
    case CssPropertyId::kPaddingLeft:
      return &style.PaddingLeft();
    default:
      return nullptr;
  }
}

// A fixed length is the same as computed and as used.
std::optional<float> UnlessFixed(const Length& length, LayoutUnit used) {
  if (length.IsFixed()) {
    return std::nullopt;
  }
  return used.ToFloat();
}

}  // namespace

bool BoxUsedLengths::IsKnownGap(CssPropertyId property_id) const {
  const CssProperty& property = CssProperty::Get(property_id);
  if (!property.Has(CssProperty::kLayoutDependent)) {
    return false;
  }
  const ComputedStyle& style = layout_object_.Style();
  if (property.IsLogical()) {
    return IsKnownGap(
        ResolveSurrogate(property, style.GetWritingMode(), style.Direction()));
  }
  if (property.IsShorthand()) {
    static const base::NoDestructor<bindings::RuntimeFeatureSet> features(
        bindings::RuntimeFeatureSet::Stable());
    return std::ranges::any_of(
        ShorthandForProperty(property_id, *features).longhands,
        [this](CssPropertyId longhand) { return IsKnownGap(longhand); });
  }

  switch (property_id) {
    case CssPropertyId::kGridTemplateColumns:
    case CssPropertyId::kGridTemplateRows:
      return layout_object_.IsLayoutGrid();
    case CssPropertyId::kTop:
    case CssPropertyId::kRight:
    case CssPropertyId::kBottom:
    case CssPropertyId::kLeft:
      if (!layout_object_.IsPositioned()) {
        return false;
      }
      break;
    default:
      break;
  }
  if (const Length* const length = PhysicalLength(style, property_id);
      length && length->IsFixed()) {
    return false;
  }
  const auto* const box = DynamicTo<LayoutBox>(layout_object_);
  if (layout_object_.View()->HasStandInLayout() ||
      (box && !box->PhysicalFragmentCount())) {
    return true;
  }
  if (IsPositionOffset(property_id)) {
    return !layout_object_.IsRelPositioned();
  }
  return property_id != CssPropertyId::kWidth &&
         property_id != CssPropertyId::kHeight &&
         !PhysicalLength(style, property_id);
}

std::optional<float> BoxUsedLengths::LengthOf(CssPropertyId longhand) const {
  if (IsPositionOffset(longhand)) {
    return PositionOffset(longhand);
  }
  const auto* const box = DynamicTo<LayoutBox>(layout_object_);
  if (!box || !box->PhysicalFragmentCount()) {
    return std::nullopt;
  }
  const ComputedStyle& style = box->Style();
  switch (longhand) {
    case CssPropertyId::kWidth:
      return UsedBoxSize(*box).width.ToFloat();
    case CssPropertyId::kHeight:
      return UsedBoxSize(*box).height.ToFloat();
    case CssPropertyId::kMarginTop:
      return UnlessFixed(style.MarginTop(), Margins(*box).top);
    case CssPropertyId::kMarginRight:
      return UnlessFixed(style.MarginRight(), Margins(*box).right);
    case CssPropertyId::kMarginBottom:
      return UnlessFixed(style.MarginBottom(), Margins(*box).bottom);
    case CssPropertyId::kMarginLeft:
      return UnlessFixed(style.MarginLeft(), Margins(*box).left);
    case CssPropertyId::kPaddingTop:
      return UnlessFixed(style.PaddingTop(), ComputedPadding(*box).top);
    case CssPropertyId::kPaddingRight:
      return UnlessFixed(style.PaddingRight(), ComputedPadding(*box).right);
    case CssPropertyId::kPaddingBottom:
      return UnlessFixed(style.PaddingBottom(), ComputedPadding(*box).bottom);
    case CssPropertyId::kPaddingLeft:
      return UnlessFixed(style.PaddingLeft(), ComputedPadding(*box).left);
    default:
      return std::nullopt;
  }
}

std::optional<float> BoxUsedLengths::PositionOffset(
    CssPropertyId property) const {
  if (!layout_object_.IsRelPositioned()) {
    return std::nullopt;
  }
  const ComputedStyle& style = layout_object_.Style();
  const Length* const offset = PhysicalLength(style, property);
  const Length* opposite = nullptr;
  bool is_horizontal = false;
  switch (property) {
    case CssPropertyId::kLeft:
      opposite = &style.Right();
      is_horizontal = true;
      break;
    case CssPropertyId::kRight:
      opposite = &style.Left();
      is_horizontal = true;
      break;
    case CssPropertyId::kTop:
      opposite = &style.Bottom();
      break;
    case CssPropertyId::kBottom:
      opposite = &style.Top();
      break;
    default:
      NOTREACHED();
  }

  const auto* const box = DynamicTo<LayoutBox>(layout_object_);
  const auto containing_block_size = [box, is_horizontal] {
    return is_horizontal ==
                   box->ContainingBlock()->Style().IsHorizontalWritingMode()
               ? ContainingBlockInlineSize(*box)
               : ContainerBlockSize(*box);
  };
  if ((offset->IsPercent() || offset->IsCalculated()) && box) {
    return ValueForLength(*offset, containing_block_size()).ToFloat();
  }
  if (!offset->IsAuto()) {
    return std::nullopt;
  }
  // If e.g. left is auto and right is not auto, then left's computed value is
  // negative right. So we get the opposite length unit and see if it is auto.
  if (opposite->IsAuto()) {
    return 0;
  }
  if (opposite->IsPercent() || opposite->IsCalculated()) {
    if (!box) {
      return std::nullopt;
    }
    return -FloatValueForLength(*opposite, containing_block_size().ToFloat());
  }
  return -opposite->Pixels();
}

}  // namespace mitto
