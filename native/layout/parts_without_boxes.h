// The boxes that Chrome lays out by parts of the element which have none here.

#ifndef MITTO_LAYOUT_PARTS_WITHOUT_BOXES_H_
#define MITTO_LAYOUT_PARTS_WITHOUT_BOXES_H_

namespace mitto {

class LayoutBox;

// Whether Chrome lays out or sizes the box, a flexible box or a grid, by parts
// that have no boxes here, so that its layout is not Chrome's: those of the
// element's own shadow tree in a `details`, a `marquee` and an `input` for a
// date or a time.
bool HasPartsWithoutBoxes(const LayoutBox& box);

}  // namespace mitto

#endif  // MITTO_LAYOUT_PARTS_WITHOUT_BOXES_H_
