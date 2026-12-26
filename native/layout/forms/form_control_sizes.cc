#include "mitto/layout/forms/form_control_sizes.h"

#include <algorithm>
#include <cmath>

#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/text_utils.h"
#include "mitto/style/computed_style.h"

namespace mitto {

LayoutUnit FileUploadControlIntrinsicInlineSize(const HTMLInputElement& input,
                                                const LayoutBox& box) {
  // The margin-inline-end that the user agent's sheet gives
  // ::-webkit-file-upload-button.
  constexpr int kAfterButtonSpacing = 4;
  // The room for a file's name, in characters as wide as "0".
  constexpr int kDefaultWidthNumChars = 34;
  const float min_default_label_width =
      kDefaultWidthNumChars * ComputeTextWidth(u"0", box.Style());

  const std::u16string label =
      Locale::DefaultLocale().QueryString(Locale::StringId::kFileNoFileLabel);
  float default_label_width = ComputeTextWidth(label, box.Style());
  const HTMLInputElement* const button = input.GetInputType().UploadButton();
  if (auto* const button_box =
          button ? DynamicTo<LayoutBox>(button->GetLayoutObject()) : nullptr) {
    const ComputedStyle& button_style = button_box->Style();
    const WritingMode mode = button_style.GetWritingMode();
    ConstraintSpaceBuilder builder(mode, button_style.GetWritingDirection(),
                                   /*is_new_fc=*/true);
    const LayoutUnit max =
        BlockNode(button_box)
            .ComputeMinMaxSizes(mode, SizeType::kIntrinsic,
                                builder.ToConstraintSpace(),
                                MinMaxSizesInput::Unconstrained())
            .sizes.max_size;
    default_label_width +=
        max + (kAfterButtonSpacing * box.Style().EffectiveZoom());
  }
  return LayoutUnit(
      std::ceil(std::max(min_default_label_width, default_label_width)));
}

LayoutUnit SliderIntrinsicInlineSize(const LayoutBox& box) {
  constexpr int kDefaultTrackLength = 129;
  return LayoutUnit(kDefaultTrackLength * box.Style().EffectiveZoom());
}

LogicalSize CheckboxIntrinsicSize(const LayoutBox& box) {
  // WebThemeEngineDefault::GetSize() of either part on every system.
  constexpr int kSide = 13;
  const LayoutUnit side(kSide * box.Style().EffectiveZoom());
  return LogicalSize(side, side);
}

}  // namespace mitto
