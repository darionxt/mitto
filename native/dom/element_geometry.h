// What the geometry of elements shares with the hit test (element_geometry.cc).

#ifndef MITTO_DOM_ELEMENT_GEOMETRY_H_
#define MITTO_DOM_ELEMENT_GEOMETRY_H_

#include <string_view>

namespace mitto {

class LayoutView;

// Reports `member` as a Known Gap once a box of `view` is laid out by what only
// stands in for its kind of layout, as a table is, since what `member` reads
// off the boxes may not be Chrome's then.
void ReportIfStandInLayout(const LayoutView& view, std::string_view member);

}  // namespace mitto

#endif  // MITTO_DOM_ELEMENT_GEOMETRY_H_
