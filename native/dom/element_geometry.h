// What the geometry of elements shares with the hit test (element_geometry.cc).

#ifndef MITTO_DOM_ELEMENT_GEOMETRY_H_
#define MITTO_DOM_ELEMENT_GEOMETRY_H_

#include <string_view>

#include "ui/gfx/geometry/size.h"

namespace mitto {

class Element;
class LayoutView;
class Node;

// Document::UpdateStyleAndLayoutForNode(): brings the styles and the layout up
// to date for a read of `node`, which a node outside the document skips, as it
// has no box to read.
void UpdateStyleAndLayoutForNode(const Node& node);

// The size of the content box of `element` after a layout, in CSS pixels
// rounded as Blink's ImageInputType rounds it, or an empty one without a box,
// for `member`.
gfx::Size ContentBoxSizeOfImageInput(const Element& element,
                                     std::string_view member);

// Reports `member` as a Known Gap, as getComputedStyle() reports a length
// that it reads off a box that is not Chrome's. A test's isolate, which has no
// Page's data, hears of nothing.
void ReportKnownGapOfGeometry(std::string_view member);

// The same when the rects of `element` in the viewport may not be Chrome's, by
// its layout or by a motion path on the way.
void ReportIfKnownGapOfRects(const Element& element, std::string_view member);

// Reports `member` as a Known Gap once a box of `view` is laid out by what only
// stands in for its kind of layout, as a table is, since what `member` reads
// off the boxes may not be Chrome's then.
void ReportIfStandInLayout(const LayoutView& view, std::string_view member);

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_GEOMETRY_H_
