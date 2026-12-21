// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The geometry of boxes that scripts read: how points, quads and visual rects
// map between boxes, and the sizes and offsets of CSSOM View, through the
// members of elements that give them. Blink's cases of boxes in the flow, and
// ours. Blink's cases of positioned boxes wait for their layout.
//
// Upstream: third_party/blink/renderer/core/layout/map_coordinates_test.cc

#include "mitto/layout/map_coordinates.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/dom_rect_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/mouse_event_geometry.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// A document laid out in its page, by a box tree of its own, as no window
// shows it.
class LaidOutDocument {
 public:
  explicit LaidOutDocument(std::u16string_view markup,
                           const StyledDocumentOptions& options = {})
      : document_(markup, options),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {
    tree_->Update();
    tree_->Layout(document_.Engine().InitialContainingBlockSize());
  }

  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  Element& ById(std::u16string_view host, std::u16string_view id) const {
    return document_.ById(host, id);
  }
  HTMLElement& HTMLById(std::u16string_view id) const {
    return static_cast<HTMLElement&>(ById(id));
  }
  const LayoutObject& Object(std::u16string_view id) const {
    return *ById(id).GetLayoutObject();
  }
  const LayoutBox& Box(std::u16string_view id) const {
    return To<LayoutBox>(Object(id));
  }
  const LayoutView& View() const { return tree_->View(); }

 private:
  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

PhysicalOffset Offset(int left, int top) {
  return PhysicalOffset(LayoutUnit(left), LayoutUnit(top));
}

std::string ToText(const PhysicalOffset& offset) {
  return base::StrCat({base::NumberToString(offset.left.ToDouble()), ",",
                       base::NumberToString(offset.top.ToDouble())});
}

std::string ToText(const gfx::RectF& rect) {
  return rect.ToString();
}

std::string ToText(const PhysicalRect& rect) {
  return ToText(gfx::RectF(rect));
}

std::string ToText(const DOMRect& rect) {
  return ToText(gfx::RectF(rect.X(), rect.Y(), rect.Width(), rect.Height()));
}

const LayoutBoxModelObject* ParentOf(const LayoutObject& object) {
  return To<LayoutBoxModelObject>(object.Parent());
}

// The rect of `object`'s border box, as it shows in the viewport.
std::string VisualRect(const LayoutObject& object,
                       VisualRectFlags flags = {},
                       bool* intersects = nullptr) {
  PhysicalRect rect = PhysicalBorderBoxRect(To<LayoutBox>(object));
  const bool result =
      MapToVisualRectInAncestorSpace(object, nullptr, rect, flags);
  if (intersects) {
    *intersects = result;
  }
  return ToText(rect);
}

}  // namespace

TEST(MapCoordinatesTest, SimpleBlock) {
  const LaidOutDocument document(
      uR"HTML(
    <div style='margin:666px; border:8px solid; padding:7px;'>
        <div id='target' style='margin:10px; border:666px;
    padding:666px;'></div>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, Offset(100, 100), ParentOf(target));
  EXPECT_EQ(ToText(mapped_point), "125,125");
  mapped_point = AncestorToLocalPoint(target, ParentOf(target), mapped_point);
  EXPECT_EQ(ToText(mapped_point), "100,100");
}

TEST(MapCoordinatesTest, OverflowClip) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='overflow' style='height: 100px; width: 100px; border:8px
    solid; padding:7px; overflow:scroll'>
        <div style='height:200px; width:200px'></div>
        <div id='target' style='margin:10px; border:666px;
    padding:666px;'></div>
    </div>
  )HTML");

  const LayoutObject& target = document.Object(u"target");
  const LayoutBox& overflow = document.Box(u"overflow");
  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, Offset(100, 100), &overflow);
  EXPECT_EQ(ToText(mapped_point), "125,325");
  mapped_point = AncestorToLocalPoint(target, &overflow, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "100,100");
}

TEST(MapCoordinatesTest, RelPosBlock) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='container' style='margin:666px; border:8px solid;
    padding:7px;'>
        <div id='middle' style='margin:30px; border:1px solid;'>
            <div id='target' style='position:relative; left:50px; top:50px;
    margin:10px; border:666px; padding:666px;'></div>
        </div>
    </div>
  )HTML");

  const LayoutBox& target = document.Box(u"target");
  const LayoutBox& container = document.Box(u"container");

  PhysicalOffset mapped_point =
      LocalToAncestorPoint(target, PhysicalOffset(), &container);
  EXPECT_EQ(ToText(mapped_point), "106,106");
  mapped_point = AncestorToLocalPoint(target, &container, Offset(110, 110));
  EXPECT_EQ(ToText(mapped_point), "4,4");

  // Walk each ancestor in the chain separately, to verify each step on the way.
  const LayoutBox& middle = document.Box(u"middle");

  mapped_point = LocalToAncestorPoint(target, PhysicalOffset(), &middle);
  EXPECT_EQ(ToText(mapped_point), "61,61");

  mapped_point = LocalToAncestorPoint(middle, mapped_point, &container);
  EXPECT_EQ(ToText(mapped_point), "106,106");

  mapped_point = AncestorToLocalPoint(middle, &container, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "61,61");

  mapped_point = AncestorToLocalPoint(target, &middle, mapped_point);
  EXPECT_EQ(ToText(mapped_point), "0,0");
}

TEST(MapCoordinatesTest, QuadsOfABox) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='a' style='margin:5px 10px; border:2px solid; padding:3px;
    width:50px; height:20px'></div>
  )HTML");

  std::vector<gfx::QuadF> quads;
  AbsoluteQuads(document.Object(u"a"), quads);
  ASSERT_EQ(quads.size(), 1u);
  EXPECT_EQ(ToText(quads[0].BoundingBox()), "10,5 60x30");
  EXPECT_EQ(ToText(AbsoluteBoundingBoxRectF(document.Object(u"a"))),
            "10,5 60x30");
}

TEST(MapCoordinatesTest, VisualRectInAnOverflowClip) {
  // Each clip is 60px high, 10px below the one before.
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='clip' style='overflow:hidden; width:100px; height:50px;
    border:5px solid; margin:10px'>
      <div id='inside' style='width:300px; height:300px;
      margin-left:20px'></div>
    </div>
    <div style='overflow:hidden; width:100px; height:50px; border:5px solid;
    margin:10px'>
      <div id='edge' style='width:30px; height:30px; margin-left:100px'></div>
    </div>
    <div style='overflow:hidden; width:100px; height:50px; border:5px solid;
    margin:10px'>
      <div id='outside' style='width:30px; height:30px;
      margin-left:120px'></div>
    </div>
  )HTML");

  bool intersects = false;
  EXPECT_EQ(VisualRect(document.Object(u"inside"), {}, &intersects),
            "35,15 80x50");
  EXPECT_TRUE(intersects);
  EXPECT_EQ(VisualRect(document.Object(u"inside"),
                       {VisualRectFlag::kSkipAncestorAndViewportClips}),
            "35,15 300x300");

  // At the clip's right edge, which only an inclusive intersection counts.
  // Otherwise nothing is left, not even a place.
  EXPECT_EQ(VisualRect(document.Object(u"edge"), {}, &intersects), "0,0 0x0");
  EXPECT_FALSE(intersects);
  EXPECT_EQ(VisualRect(document.Object(u"edge"),
                       {VisualRectFlag::kEdgeInclusive}, &intersects),
            "115,85 0x30");
  EXPECT_TRUE(intersects);

  VisualRect(document.Object(u"outside"), {VisualRectFlag::kEdgeInclusive},
             &intersects);
  EXPECT_FALSE(intersects);

  // The clip's own border box is not in its clip.
  EXPECT_EQ(VisualRect(document.Object(u"clip")), "10,10 110x60");
}

TEST(MapCoordinatesTest, VisualRectWithOverflowClipMargin) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div style='overflow:clip; overflow-clip-margin:10px; width:100px;
    height:50px; border:5px solid; margin:10px'>
      <div id='inside' style='width:300px; height:300px;
      margin-left:20px'></div>
    </div>
    <div style='overflow-x:clip; width:100px; height:50px; border:5px solid;
    margin:10px'>
      <div id='one_axis' style='width:300px; height:300px;
      margin-left:20px'></div>
    </div>
  )HTML");

  EXPECT_EQ(VisualRect(document.Object(u"inside")), "35,15 90x60");
  // Clipped along x alone. The box starts below the first, which is 60px high
  // with a margin of 10px.
  EXPECT_EQ(VisualRect(document.Object(u"one_axis")), "35,85 80x300");
}

TEST(MapCoordinatesTest, ScrollAndClientSizes) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='scroller' style='overflow:auto; width:100px; height:100px;
    border:3px solid; padding:4px'>
      <div style='width:300px; height:250px'></div>
    </div>
    <div id='visible' style='width:100px; height:50px; padding:5px'>
      <div style='width:200px; height:300px'></div>
    </div>
  )HTML");

  // The scroller's overflow, with its padding at each end.
  Element& scroller = document.ById(u"scroller");
  EXPECT_EQ(scroller.ScrollWidth(), 308);
  EXPECT_EQ(scroller.ScrollHeight(), 258);
  EXPECT_EQ(scroller.ClientTop(), 3);
  EXPECT_EQ(scroller.ClientLeft(), 3);
  // Without the scrollbars, as wide as the Machine's are.
  const LayoutBox& scroller_box = document.Box(u"scroller");
  const Scrollbars& scrollbars = *scroller_box.GetScrollbars();
  EXPECT_EQ(scroller.ClientWidth(),
            108 - scrollbars.VerticalWidth(scroller_box));
  EXPECT_EQ(scroller.ClientHeight(),
            108 - scrollbars.HorizontalHeight(scroller_box));

  // A box that is no scroll container: its padding box, or its overflow from
  // its padding box's corner.
  Element& visible = document.ById(u"visible");
  EXPECT_EQ(visible.ScrollWidth(), 205);
  EXPECT_EQ(visible.ScrollHeight(), 305);
  EXPECT_EQ(visible.ClientWidth(), 110);
  EXPECT_EQ(visible.ClientHeight(), 60);
}

TEST(MapCoordinatesTest, ContentsSizeOfTheView) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <div style='height:2000px'></div>
  )HTML");

  // The body's margins of 8px are above and below.
  EXPECT_EQ(ScrollContainerContentsSize(document.View()).height(), 2016);
}

TEST(MapCoordinatesTest, OffsetsAndOffsetParent) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='rel' style='position:relative; margin:10px; border:2px solid'>
      <div id='a' style='margin:5px; border:1px solid; width:20px;
      height:30px'></div>
    </div>
  )HTML");

  HTMLElement& a = document.HTMLById(u"a");
  EXPECT_EQ(a.UnclosedOffsetParent(), &document.ById(u"rel"));
  // From the padding box of the offset parent.
  EXPECT_EQ(a.OffsetTopForBinding(), 5);
  EXPECT_EQ(a.OffsetLeftForBinding(), 5);
  EXPECT_EQ(a.OffsetWidthForBinding(), 22);
  EXPECT_EQ(a.OffsetHeightForBinding(), 32);

  // From the body's border box. Its margin and that of `rel` are one.
  HTMLElement& rel = document.HTMLById(u"rel");
  HTMLElement& body = *rel.GetDocument().Body();
  EXPECT_EQ(rel.UnclosedOffsetParent(), &body);
  EXPECT_EQ(rel.OffsetTopForBinding(), 10);
  EXPECT_EQ(rel.OffsetLeftForBinding(), 10);

  EXPECT_FALSE(body.UnclosedOffsetParent());
  EXPECT_EQ(body.OffsetTopForBinding(), 0);
}

TEST(MapCoordinatesTest, OffsetParentOutOfAShadowTree) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='host' style='position:relative; padding-top:2px'>
      <template shadowrootmode='open'>
        <div id='inner' style='position:relative; padding-top:7px'>
          <slot></slot>
        </div>
      </template>
      <div id='slotted' style='margin-top:3px'></div>
    </div>
  )HTML");

  // The slotted element cannot see `inner`, so its offsets go through it to
  // the host.
  HTMLElement& slotted = document.HTMLById(u"slotted");
  EXPECT_EQ(slotted.UnclosedOffsetParent(), &document.ById(u"host"));
  EXPECT_EQ(slotted.OffsetTopForBinding(), 12);

  // An element of the shadow tree sees `inner`.
  auto& inner = static_cast<HTMLElement&>(document.ById(u"host", u"inner"));
  EXPECT_EQ(inner.UnclosedOffsetParent(), &document.ById(u"host"));
  EXPECT_EQ(inner.OffsetTopForBinding(), 2);
}

TEST(MapCoordinatesTest, ClientRectsAreDividedByTheScale) {
  StyledDocumentOptions options;
  options.scale = 2;
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='a' style='margin-left:3px; width:10.5px; height:7px'></div>
    <div id='zoomed' style='zoom:2; width:5px; height:5px'></div>
    <span id='none' style='display:none'></span>
  )HTML",
      options);

  Element& a = document.ById(u"a");
  EXPECT_EQ(ToText(*a.GetBoundingClientRectForBinding()), "3,0 10.5x7");
  const DOMRectList& rects = *a.GetClientRects();
  ASSERT_EQ(rects.Length(), 1u);
  EXPECT_EQ(ToText(*rects.Item(0)), "3,0 10.5x7");
  EXPECT_FALSE(rects.Item(1));
  // Rounded once divided.
  EXPECT_EQ(static_cast<HTMLElement&>(a).OffsetWidthForBinding(), 11);
  EXPECT_EQ(static_cast<HTMLElement&>(a).OffsetLeftForBinding(), 3);
  EXPECT_DOUBLE_EQ(a.CurrentCSSZoom(), 1.0);

  // CSS zoom stays in the rect, as only the display's scale is divided.
  Element& zoomed = document.ById(u"zoomed");
  EXPECT_EQ(ToText(*zoomed.GetBoundingClientRectForBinding()), "0,7 10x10");
  EXPECT_EQ(static_cast<HTMLElement&>(zoomed).OffsetWidthForBinding(), 5);
  EXPECT_DOUBLE_EQ(zoomed.CurrentCSSZoom(), 2.0);

  Element& none = document.ById(u"none");
  EXPECT_EQ(ToText(*none.GetBoundingClientRectForBinding()), "0,0 0x0");
  EXPECT_EQ(none.GetClientRects()->Length(), 0u);
}

TEST(MapCoordinatesTest, CheckVisibility) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <div id='hidden' style='visibility:hidden'></div>
    <div style='opacity:0'><div id='transparent'></div></div>
    <div id='none' style='display:none'></div>
  )HTML");

  const bindings::CheckVisibilityOptions plain;
  bindings::CheckVisibilityOptions visibility;
  visibility.check_visibility_css = true;
  bindings::CheckVisibilityOptions opacity;
  opacity.check_opacity = true;

  Element& hidden = document.ById(u"hidden");
  EXPECT_TRUE(hidden.CheckVisibility(plain));
  EXPECT_FALSE(hidden.CheckVisibility(visibility));
  EXPECT_TRUE(hidden.CheckVisibility(opacity));

  Element& transparent = document.ById(u"transparent");
  EXPECT_TRUE(transparent.CheckVisibility(visibility));
  EXPECT_FALSE(transparent.CheckVisibility(opacity));

  EXPECT_FALSE(document.ById(u"none").CheckVisibility(plain));
}

TEST(MapCoordinatesTest, MouseEventOffsetFromThePaddingBox) {
  const LaidOutDocument document(
      uR"HTML(<!doctype html>
    <body style='margin:0'>
    <div id='target' style='margin:10px; border:4px solid; width:50px;
    height:50px'></div>
    <span id='none' style='display:none'></span>
  )HTML");

  const std::optional<gfx::PointF> offset =
      MouseEventOffsetInTarget(document.ById(u"target"), gfx::PointF(20, 20));
  ASSERT_TRUE(offset);
  EXPECT_EQ(offset->ToString(), "6,6");
  EXPECT_FALSE(
      MouseEventOffsetInTarget(document.ById(u"none"), gfx::PointF(20, 20)));
}

}  // namespace mitto
