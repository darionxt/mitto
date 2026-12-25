// The boxes that Chrome lays out by parts of the element which have none here.

#ifndef MITTO_LAYOUT_PARTS_WITHOUT_BOXES_H_
#define MITTO_LAYOUT_PARTS_WITHOUT_BOXES_H_

namespace mitto {

class LayoutBox;

// Whether Chrome lays out or sizes the box, a flexible box or a grid, by parts
// that have no boxes here, so that its layout is not Chrome's: those of the
// element's own shadow tree in a `select` that uses a menu list, a `meter`, a
// `progress`, a `details`, a `marquee`, an `option`, an `optgroup` and an
// `input` other than a checkbox or a radio button, and the theme's part of a
// checkbox or a radio button of native appearance.
bool HasPartsWithoutBoxes(const LayoutBox& box);

}  // namespace mitto

#endif  // MITTO_LAYOUT_PARTS_WITHOUT_BOXES_H_
