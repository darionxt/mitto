#include "mitto/test/layout/monospace_for_test.h"

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"
#include "mitto/text/text_direction.h"

namespace mitto {

std::u16string Chars(float count) {
  return base::StrCat(
      {base::NumberToString16(static_cast<double>(count * kCharWidth)), u"px"});
}

ConstraintSpace ConstraintSpaceForAvailableSize(LayoutUnit inline_size) {
  ConstraintSpaceBuilder builder(
      WritingMode::kHorizontalTb,
      {WritingMode::kHorizontalTb, TextDirection::kLtr},
      /*is_new_fc=*/false);
  builder.SetAvailableSize(LogicalSize(inline_size, LayoutUnit::Max()));
  return builder.ToConstraintSpace();
}

LayoutUnit FragmentWidth(const LayoutBlockFlow& block) {
  return block.GetPhysicalFragment(0)->Size().width;
}

}  // namespace mitto
