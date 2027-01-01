#include "mitto/dom/element_finder.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "base/strings/strcat.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/node.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/geometry/vector2d_conversions.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {
namespace {

// What shows of the scrollport of `box`.
gfx::RectF VisiblePortOf(const LayoutBox& box, const gfx::RectF& viewport) {
  if (box.IsLayoutView()) {
    return viewport;
  }
  gfx::RectF port(OverflowClipRect(box));
  if (!MapToVisualRectInAncestorSpace(box, nullptr, port)) {
    return gfx::RectF();
  }
  port.Intersect(viewport);
  return port;
}

// How far to scroll along an axis on which something is from `start` to `end`
// and shows from `port_start` to `port_end`, which is 0 if enough of it does.
float DistanceTo(float start, float end, float port_start, float port_end) {
  const float shown = std::min(end, port_end) - std::max(start, port_start);
  if (shown >= std::min(end - start, port_end - port_start) / 2) {
    return 0;
  }
  return (start + end - port_start - port_end) / 2;
}

// How far `area` has to scroll to show `target`, as far as its content reaches
// and its user can scroll it.
gfx::Vector2d ScrollTo(ScrollableArea& area,
                       const gfx::RectF& target,
                       const gfx::RectF& port) {
  const gfx::Vector2dF wanted(
      DistanceTo(target.x(), target.right(), port.x(), port.right()),
      DistanceTo(target.y(), target.bottom(), port.y(), port.bottom()));
  const ScrollOffset offset = area.GetScrollOffset();
  gfx::Vector2dF reached = area.ClampScrollOffset(offset + wanted) - offset;
  if (!area.LatchesTo(gfx::Vector2dF(reached.x(), 0))) {
    reached.set_x(0);
  }
  if (!area.LatchesTo(gfx::Vector2dF(0, reached.y()))) {
    reached.set_y(0);
  }
  return gfx::ToRoundedVector2d(reached);
}

// The boxes that scroll `object`, from the innermost one out, each with a
// scrollable area, which a box that has not scrolled may be without so far. The
// tree of boxes keeps them alive, and nothing here changes it.
std::vector<LayoutBox*> ScrollersOf(const LayoutObject& object) {
  CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
  std::vector<LayoutBox*> scrollers;
  for (const LayoutObject* inner = &object; inner;) {
    LayoutBox* const container = inner->ContainingBlock();
    // The viewport does not scroll what is fixed to it.
    if (container &&
        !(container->IsLayoutView() && inner->IsFixedPositioned()) &&
        container->IsScrollContainer()) {
      container->EnsureScrollableArea();
      scrollers.push_back(container);
    }
    inner = container;
  }
  return scrollers;
}

}  // namespace

std::optional<ElementPlace> FindElementPlace(Element& element) {
  UpdateStyleAndLayoutForNode(element);
  const LayoutObject* const object = element.GetLayoutObject();
  if (!object || object->Style().Visibility() != EVisibility::kVisible) {
    return std::nullopt;
  }
  const std::vector<gfx::QuadF> quads = ClientQuads(element);
  const auto quad = std::ranges::find_if(quads, [](const gfx::QuadF& each) {
    return !each.BoundingBox().IsEmpty();
  });
  if (quad == quads.end()) {
    return std::nullopt;
  }
  const gfx::RectF rect = quad->BoundingBox();
  const gfx::RectF viewport(
      gfx::SizeF(FrameScrolling::VisibleViewportSize(element.GetDocument())));
  CPPGC_PLUGIN_IGNORE("The layout tree holds the boxes.")
  const std::vector<LayoutBox*> scrollers = ScrollersOf(*object);

  ElementPlace place;
  place.is_scrolling =
      std::ranges::any_of(scrollers, [](const LayoutBox* scroller) {
        return scroller->GetScrollableArea()->NeedsFrames();
      });
  // Returns whether `scroller` has to scroll to show `target`.
  const auto scrolls_to = [&](LayoutBox& scroller, const gfx::RectF& target) {
    const gfx::RectF port = VisiblePortOf(scroller, viewport);
    place.scroll = ScrollTo(*scroller.GetScrollableArea(), target, port);
    place.area = gfx::ToEnclosedRect(port);
    return !place.scroll.IsZero() && !place.area.IsEmpty();
  };
  // Each shows the next one, and the innermost one the element.
  for (size_t index = scrollers.size(); index-- > 0;) {
    if (scrolls_to(
            *scrollers[index],
            index ? AbsoluteBoundingBoxRectF(*scrollers[index - 1]) : rect)) {
      return place;
    }
  }
  // The element may be in a part of the next one that doesn't show.
  for (LayoutBox* const scroller : scrollers) {
    if (scrolls_to(*scroller, rect)) {
      return place;
    }
  }
  place.scroll = gfx::Vector2d();

  // The rect goes from the viewport's coordinates to the object's and back, as
  // only the object knows what clips it.
  gfx::RectF shown = AbsoluteToLocalQuad(*object, *quad).BoundingBox();
  if (!MapToVisualRectInAncestorSpace(*object, nullptr, shown)) {
    return std::nullopt;
  }
  shown.Intersect(viewport);
  // A pixel that is the element's at least in part, for one that is thinner.
  place.area = gfx::ToEnclosedRect(shown);
  if (place.area.IsEmpty()) {
    place.area = gfx::ToEnclosingRect(shown);
  }
  if (place.area.IsEmpty()) {
    return std::nullopt;
  }
  return place;
}

std::optional<std::u16string> FindCover(const Element& element,
                                        const gfx::Point& point) {
  const HitTestResult result = event_handling_util::PerformMouseEventHitTest(
      element.GetDocument(), gfx::PointF(point), HitTestRequest::kReadOnly);
  const Node* node = result.InnerNode();
  if (node && element.IsShadowIncludingInclusiveAncestorOf(*node)) {
    return std::nullopt;
  }
  // A text is its element's, and what a control draws in itself the control's.
  while (node && (!node->IsElementNode() || node->IsInUserAgentShadowRoot())) {
    node = node->ParentOrShadowHostNode();
  }
  if (!node) {
    return u"the page's background";
  }
  const auto& cover = static_cast<const Element&>(*node);
  const std::u16string id = cover.GetAttribute(u"id").value_or(u"");
  return id.empty()
             ? base::StrCat({u"<", cover.LocalName(), u">"})
             : base::StrCat({u"<", cover.LocalName(), u" id=\"", id, u"\">"});
}

}  // namespace mitto
