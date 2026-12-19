// The geometry of boxes that scripts read: how a point, a rect or a quad in a
// box's coordinates maps to an ancestor's, or to the view's, which are the
// viewport's, and the sizes and offsets that CSSOM View gives, as Blink's
// LayoutObject, LayoutBox, LayoutBoxModelObject and LayoutView work them out.
// They are functions here rather than members of the boxes, which they read
// only through what the boxes give.
//
// A box maps to its container by its location there, as layout placed it,
// and by the scroll offset of the container, which is 0 as nothing scrolls
// yet. The view maps to nothing further: the frames of other documents are not
// gone through. A visual rect is clipped by the containers on the way.
//
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.h
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc
// Upstream: third_party/blink/renderer/core/layout/layout_view.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc
// Upstream: third_party/blink/renderer/platform/geometry/infinite_int_rect.h

#ifndef MITTO_LAYOUT_MAP_COORDINATES_H_
#define MITTO_LAYOUT_MAP_COORDINATES_H_

#include <vector>

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/transform_state.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"

namespace mitto {

class Element;
class LayoutBox;
class LayoutBoxModelObject;
class LayoutObject;
class Node;

// Mapping between boxes. An ancestor of null is the view, whose coordinates
// are called absolute, as in Blink.

// LayoutObject::OffsetFromContainer(): the offset of `object` from
// `container`, which has to be its Container(), without transforms.
PhysicalOffset OffsetFromContainer(const LayoutObject& object,
                                   const LayoutObject& container,
                                   MapCoordinatesFlags mode = {});
// LayoutObject::OffsetFromAncestor(): the same from an ancestor container,
// through the containers between, none of which may be transformed.
PhysicalOffset OffsetFromAncestor(const LayoutObject& object,
                                  const LayoutObject* ancestor_container);

// LayoutObject::MapLocalToAncestor() and MapAncestorToLocal(): what
// `transform_state` carries, mapped from `object`'s coordinates to
// `ancestor`'s, or back.
void MapLocalToAncestor(const LayoutObject& object,
                        const LayoutBoxModelObject* ancestor,
                        TransformState& transform_state,
                        MapCoordinatesFlags mode = {});
void MapAncestorToLocal(const LayoutObject& object,
                        const LayoutBoxModelObject* ancestor,
                        TransformState& transform_state,
                        MapCoordinatesFlags mode = {});

gfx::PointF LocalToAncestorPoint(const LayoutObject& object,
                                 const gfx::PointF& local_point,
                                 const LayoutBoxModelObject* ancestor,
                                 MapCoordinatesFlags mode = {});
PhysicalOffset LocalToAncestorPoint(const LayoutObject& object,
                                    const PhysicalOffset& local_point,
                                    const LayoutBoxModelObject* ancestor,
                                    MapCoordinatesFlags mode = {});
gfx::QuadF LocalToAncestorQuad(const LayoutObject& object,
                               const gfx::QuadF& local_quad,
                               const LayoutBoxModelObject* ancestor,
                               MapCoordinatesFlags mode = {});
gfx::QuadF LocalRectToAncestorQuad(const LayoutObject& object,
                                   const PhysicalRect& rect,
                                   const LayoutBoxModelObject* ancestor,
                                   MapCoordinatesFlags mode = {});
PhysicalRect LocalToAncestorRect(const LayoutObject& object,
                                 const PhysicalRect& rect,
                                 const LayoutBoxModelObject* ancestor,
                                 MapCoordinatesFlags mode = {});

gfx::PointF AncestorToLocalPoint(const LayoutObject& object,
                                 const LayoutBoxModelObject* ancestor,
                                 const gfx::PointF& container_point,
                                 MapCoordinatesFlags mode = {});
PhysicalOffset AncestorToLocalPoint(const LayoutObject& object,
                                    const LayoutBoxModelObject* ancestor,
                                    const PhysicalOffset& container_point,
                                    MapCoordinatesFlags mode = {});
gfx::QuadF AncestorToLocalQuad(const LayoutObject& object,
                               const LayoutBoxModelObject* ancestor,
                               const gfx::QuadF& quad,
                               MapCoordinatesFlags mode = {});
PhysicalRect AncestorToLocalRect(const LayoutObject& object,
                                 const LayoutBoxModelObject* ancestor,
                                 const PhysicalRect& rect,
                                 MapCoordinatesFlags mode = {});

inline PhysicalOffset LocalToAbsolutePoint(const LayoutObject& object,
                                           const PhysicalOffset& point,
                                           MapCoordinatesFlags mode = {}) {
  return LocalToAncestorPoint(object, point, nullptr, mode);
}
inline gfx::PointF LocalToAbsolutePoint(const LayoutObject& object,
                                        const gfx::PointF& point,
                                        MapCoordinatesFlags mode = {}) {
  return LocalToAncestorPoint(object, point, nullptr, mode);
}
inline gfx::QuadF LocalToAbsoluteQuad(const LayoutObject& object,
                                      const gfx::QuadF& quad,
                                      MapCoordinatesFlags mode = {}) {
  return LocalToAncestorQuad(object, quad, nullptr, mode);
}
inline gfx::QuadF LocalRectToAbsoluteQuad(const LayoutObject& object,
                                          const PhysicalRect& rect,
                                          MapCoordinatesFlags mode = {}) {
  return LocalRectToAncestorQuad(object, rect, nullptr, mode);
}
inline PhysicalRect LocalToAbsoluteRect(const LayoutObject& object,
                                        const PhysicalRect& rect,
                                        MapCoordinatesFlags mode = {}) {
  return LocalToAncestorRect(object, rect, nullptr, mode);
}
inline PhysicalOffset AbsoluteToLocalPoint(const LayoutObject& object,
                                           const PhysicalOffset& point,
                                           MapCoordinatesFlags mode = {}) {
  return AncestorToLocalPoint(object, nullptr, point, mode);
}
inline gfx::PointF AbsoluteToLocalPoint(const LayoutObject& object,
                                        const gfx::PointF& point,
                                        MapCoordinatesFlags mode = {}) {
  return AncestorToLocalPoint(object, nullptr, point, mode);
}
inline gfx::QuadF AbsoluteToLocalQuad(const LayoutObject& object,
                                      const gfx::QuadF& quad,
                                      MapCoordinatesFlags mode = {}) {
  return AncestorToLocalQuad(object, nullptr, quad, mode);
}
inline PhysicalRect AbsoluteToLocalRect(const LayoutObject& object,
                                        const PhysicalRect& rect,
                                        MapCoordinatesFlags mode = {}) {
  return AncestorToLocalRect(object, nullptr, rect, mode);
}

// LayoutObject::QuadsInAncestor(): the border box quads of `object` in
// `ancestor`'s coordinates, one for each fragment of a box, and those of
// the view's visible rect for the view. Inline boxes and text give none yet,
// as lines have no geometry yet.
void QuadsInAncestor(const LayoutObject& object,
                     std::vector<gfx::QuadF>& quads,
                     const LayoutBoxModelObject* ancestor,
                     MapCoordinatesFlags mode = {});
inline void AbsoluteQuads(const LayoutObject& object,
                          std::vector<gfx::QuadF>& quads,
                          MapCoordinatesFlags mode = {}) {
  QuadsInAncestor(object, quads, nullptr, mode);
}
// LayoutObject::AbsoluteBoundingBoxRectF() and AbsoluteBoundingBoxRect(): the
// bounds of the absolute quads, the second in whole pixels around them.
gfx::RectF AbsoluteBoundingBoxRectF(const LayoutObject& object,
                                    MapCoordinatesFlags flags = {});
gfx::Rect AbsoluteBoundingBoxRect(const LayoutObject& object,
                                  MapCoordinatesFlags flags = {});

// The rects of a box, in its own coordinates.
PhysicalRect PhysicalBorderBoxRect(const LayoutBox& box);
PhysicalRect PhysicalContentBoxRect(const LayoutBox& box);

// Visual rects: what of a rect in `object`'s coordinates shows in
// `ancestor`'s, or in the viewport's for null, as Blink's
// LayoutObject::MapToVisualRectInAncestorSpace() works it out without paint
// property trees: clipped by the overflow clips of the containers on the way,
// with `overflow-clip-margin`, by the `clip` property, and by paint
// containment. The viewport's clip is the view's overflow clip. False where
// the rect is clipped away, or with kEdgeInclusive where it misses the clip.
bool MapToVisualRectInAncestorSpace(const LayoutObject& object,
                                    const LayoutBoxModelObject* ancestor,
                                    PhysicalRect& rect,
                                    VisualRectFlags visual_rect_flags = {});
bool MapToVisualRectInAncestorSpace(const LayoutObject& object,
                                    const LayoutBoxModelObject* ancestor,
                                    gfx::RectF& rect,
                                    VisualRectFlags visual_rect_flags = {});

// LayoutBox::ClippingRect(): the rect that `box` clips its contents to, in
// its own coordinates: its overflow clip, OverflowClipRect(), and that of the
// `clip` property, CSSClipRect(), or an infinite rect for none.
PhysicalRect ClippingRect(const LayoutBox& box);
PhysicalRect OverflowClipRect(const LayoutBox& box);
PhysicalRect CSSClipRect(const LayoutBox& box);

// LayoutBox::ScrolledContentOffset(): how far a scroll container has
// scrolled, which is 0 as nothing scrolls yet.
PhysicalOffset ScrolledContentOffset(const LayoutBox& box);
// PaintLayerScrollableArea's overflow rect of a scroll container: its
// scrollable overflow, at least its padding box, which ScrollWidth() and
// ScrollHeight() give the size of.
PhysicalRect ScrollContainerOverflowRect(const LayoutBox& box);
// PaintLayerScrollableArea::ContentsSize(): the same in whole pixels, from
// the padding box's corner, as the viewport's is read.
gfx::Size ScrollContainerContentsSize(const LayoutBox& box);

// LayoutBox::ScrollWidth() and ScrollHeight().
LayoutUnit ScrollWidth(const LayoutBox& box);
LayoutUnit ScrollHeight(const LayoutBox& box);

// The shadow root or document that `node` is in, which is its tree scope in
// Blink.
const Node& TreeScopeRoot(const Node& node);
// Element::GetAncestorTreeScopes(): the tree scope of `element`, and that of
// the host of each shadow tree on the way up.
std::vector<const Node*> AncestorTreeScopes(const Element& element);

// LayoutObject::OffsetParent(): the element that `object`'s offsetLeft and
// offsetTop count from. With a `base`, it is never in a shadow tree that
// `base` cannot see into; with null, it may be in any tree.
Element* OffsetParent(const LayoutObject& object, const Element* base);
// LayoutBoxModelObject::OffsetPoint(): offsetLeft and offsetTop from
// `offset_parent`'s padding box, which is from the body's border box, as
// Blink's AdjustedPositionRelativeTo() has it, or from the view for null.
PhysicalOffset OffsetPoint(const LayoutBoxModelObject& object,
                           const Element* offset_parent);
// LayoutBoxModelObject::OffsetWidth() and OffsetHeight(): the size of the
// bounds of the fragments, relative to the first.
LayoutUnit OffsetWidth(const LayoutBoxModelObject& object);
LayoutUnit OffsetHeight(const LayoutBoxModelObject& object);

}  // namespace mitto

#endif  // MITTO_LAYOUT_MAP_COORDINATES_H_
