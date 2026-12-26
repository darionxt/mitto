// The sizes that controls other than text fields have of their own.
//
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc

#ifndef MITTO_LAYOUT_FORMS_FORM_CONTROL_SIZES_H_
#define MITTO_LAYOUT_FORMS_FORM_CONTROL_SIZES_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/logical_size.h"

namespace mitto {

class HTMLInputElement;
class LayoutBox;

// The content of a file input: its button and the text beside it.
LayoutUnit FileUploadControlIntrinsicInlineSize(const HTMLInputElement& input,
                                                const LayoutBox& box);

// The content of a range input, and of the box around its track.
LayoutUnit SliderIntrinsicInlineSize(const LayoutBox& box);

// The content of a box that the theme draws as a checkbox or a radio button.
LogicalSize CheckboxIntrinsicSize(const LayoutBox& box);

}  // namespace mitto

#endif  // MITTO_LAYOUT_FORMS_FORM_CONTROL_SIZES_H_
