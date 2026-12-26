// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layers of a hit test and what it hits: the flags that the layers keep
// of those inside them, the order of stacking, clips, transforms, scrollbars,
// what does not take hits, and the text and inline boxes of lines, with the
// positions that a hit gives. Blink's cases, and ours. Those of Blink's that
// hit test a rect or ask for a root scroller are not here, as no hit test here
// does.
//
// Upstream: third_party/blink/renderer/core/paint/paint_layer_test.cc

#include "mitto/layout/paint_layer.h"

#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/style_engine.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// A document in standards mode laid out in its page, by a box tree of its own,
// as no window shows it, in a viewport of 800 by 600 pixels.
class LaidOutDocument {
 public:
  explicit LaidOutDocument(std::u16string_view markup)
      : document_(base::StrCat({u"<!DOCTYPE html>", markup})),
        tree_(bindings::MakeGarbageCollected<BoxTree>(*document_,
                                                      document_.Engine())) {
    tree_->Update();
    tree_->Layout(document_.Engine().InitialContainingBlockSize());
  }

  Element& ById(std::u16string_view id) const { return document_.ById(id); }
  const LayoutObject& Object(std::u16string_view id) const {
    return *ById(id).GetLayoutObject();
  }
  const LayoutView& View() const { return tree_->View(); }

  void ScrollTo(std::u16string_view id, float x, float y) const {
    Scroll(*To<LayoutBox>(ById(id).GetLayoutObject()), x, y);
  }
  void ScrollViewportTo(float x, float y) const { Scroll(tree_->View(), x, y); }

 private:
  static void Scroll(LayoutBox& box, float x, float y) {
    box.EnsureScrollableArea().SetProgrammaticScrollOffset(
        ScrollOffset(x, y), ScrollBehavior::kInstant);
  }

  const StyledDocument document_;
  const cppgc::Persistent<BoxTree> tree_;
};

// The layer of `object` among those of `layers`, or null if it has none.
PaintLayer* LayerOf(PaintLayerTree& layers, const LayoutObject& object) {
  std::vector<PaintLayer*> stack = {&layers.RootLayer()};
  while (!stack.empty()) {
    PaintLayer* const layer = stack.back();
    stack.pop_back();
    if (&layer->GetLayoutObject() == &object) {
      return layer;
    }
    for (PaintLayer* child = layer->FirstChild(); child;
         child = child->NextSibling()) {
      stack.push_back(child);
    }
  }
  return nullptr;
}

// The ID of an element, or its name if it has none.
std::string Name(const Node* node) {
  if (!node) {
    return "null";
  }
  if (node->IsDocumentNode()) {
    return "#document";
  }
  if (!node->IsElementNode()) {
    return "#text";
  }
  const auto& element = static_cast<const Element&>(*node);
  if (const std::optional<std::u16string> id = element.GetAttribute(u"id")) {
    return base::UTF16ToUTF8(*id);
  }
  return base::UTF16ToUTF8(element.LocalName());
}

// What a hit test of the view at `x`, `y` hits, as Blink's
// RenderingTest::HitTest() asks.
std::string HitTest(const LaidOutDocument& document,
                    float x,
                    float y,
                    const LayoutObject* stop_node = nullptr) {
  const HitTestLocation location(gfx::PointF(x, y));
  HitTestResult result(
      HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive,
                     stop_node),
      location);
  HitTestView(document.View(), location, result);
  return Name(result.InnerElement());
}

// The node that a hit test of the view at `x`, `y` hits, which is the text
// where a point hits text, and the position of a caret there.
struct NodeAndPosition {
  std::string node;
  std::string position;
};
NodeAndPosition HitTestNode(const LaidOutDocument& document, float x, float y) {
  const HitTestLocation location(gfx::PointF(x, y));
  HitTestResult result(
      HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
      location);
  HitTestView(document.View(), location, result);
  const Position position = result.GetPosition().GetPosition();
  return {Name(result.InnerNode()),
          position.IsNull()
              ? "null"
              : base::StrCat({Name(position.ComputeContainerNode()), " ",
                              base::NumberToString(
                                  position.ComputeOffsetInContainerNode())})};
}

// The center of the bounds of the quads of `object` in the view.
gfx::PointF CenterOf(const LayoutObject& object) {
  return AbsoluteBoundingBoxRectF(object).CenterPoint();
}

// What a hit test that lists all it hits there gives, as elementsFromPoint()
// asks, from the topmost.
std::string ListHitTest(const LaidOutDocument& document, float x, float y) {
  const HitTestLocation location(gfx::PointF(x, y));
  HitTestResult result(
      HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive |
                     HitTestRequest::kListBased |
                     HitTestRequest::kPenetratingList),
      location);
  HitTestView(document.View(), location, result);
  std::vector<std::string> names;
  for (const Node* node : result.ListBasedTestResult()) {
    names.push_back(Name(node));
  }
  return base::JoinString(names, " ");
}

}  // namespace

TEST(PaintLayerTest, HasSelfPaintingDescendant) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='parent' style='position: relative'>
      <div id='child' style='position: relative'>
        <div></div>
      </div>
    </div>
  )HTML");
  PaintLayerTree layers(document.View());
  const PaintLayer* parent = LayerOf(layers, document.Object(u"parent"));
  const PaintLayer* child = LayerOf(layers, document.Object(u"child"));
  ASSERT_TRUE(parent && child);

  EXPECT_TRUE(parent->HasSelfPaintingLayerDescendant());
  EXPECT_FALSE(child->HasSelfPaintingLayerDescendant());
}

TEST(PaintLayerTest, HasSelfPaintingDescendantNotSelfPainting) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='parent' style='position: relative'>
      <div id='child' style='overflow: auto'>
        <div></div>
      </div>
    </div>
  )HTML");
  PaintLayerTree layers(document.View());
  const PaintLayer* parent = LayerOf(layers, document.Object(u"parent"));
  const PaintLayer* child = LayerOf(layers, document.Object(u"child"));
  ASSERT_TRUE(parent && child);

  EXPECT_FALSE(child->IsSelfPaintingLayer());
  EXPECT_FALSE(parent->HasSelfPaintingLayerDescendant());
  EXPECT_FALSE(child->HasSelfPaintingLayerDescendant());
}

TEST(PaintLayerTest, HasVisibleSelfPaintingDescendant) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='invisible' style='position:relative'>
      <div id='visible' style='visibility: visible; position: relative'>
      </div>
    </div>
  )HTML");
  PaintLayerTree layers(document.View());
  const PaintLayer* invisible = LayerOf(layers, document.Object(u"invisible"));
  const PaintLayer* visible = LayerOf(layers, document.Object(u"visible"));
  ASSERT_TRUE(invisible && visible);

  EXPECT_TRUE(invisible->HasVisibleSelfPaintingDescendant());
  EXPECT_FALSE(visible->HasVisibleSelfPaintingDescendant());
}

TEST(PaintLayerTest, HiddenLayerWithVisibleContent) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='hidden' style='visibility: hidden; position: relative'>
      <div style='visibility: visible'></div>
    </div>
    <div id='empty' style='visibility: hidden; position: relative'>
      <div style='position: relative; visibility: visible'></div>
    </div>
  )HTML");
  PaintLayerTree layers(document.View());
  const PaintLayer* hidden = LayerOf(layers, document.Object(u"hidden"));
  const PaintLayer* empty = LayerOf(layers, document.Object(u"empty"));
  ASSERT_TRUE(hidden && empty);

  // A box of the layer shows, which one of a layer of its own does not count
  // for.
  EXPECT_TRUE(hidden->HasVisibleContent());
  EXPECT_FALSE(empty->HasVisibleContent());
  EXPECT_TRUE(empty->HasVisibleSelfPaintingDescendant());
}

TEST(PaintLayerTest, Has3DTransformedDescendant) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='parent' style='position:relative; z-index: 0'>
      <div id='child' style='transform: translateZ(1px)'>
      </div>
    </div>
  )HTML");
  PaintLayerTree layers(document.View());
  const PaintLayer* parent = LayerOf(layers, document.Object(u"parent"));
  const PaintLayer* child = LayerOf(layers, document.Object(u"child"));
  ASSERT_TRUE(parent && child);

  EXPECT_TRUE(parent->Has3DTransformedDescendant());
  EXPECT_FALSE(child->Has3DTransformedDescendant());
}

TEST(PaintLayerTest, Has3DTransformedDescendantNotStacking) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='parent' style='position:relative;'>
      <div id='child' style='transform: translateZ(1px)'>
      </div>
    </div>
  )HTML");
  PaintLayerTree layers(document.View());
  const PaintLayer* parent = LayerOf(layers, document.Object(u"parent"));
  const PaintLayer* child = LayerOf(layers, document.Object(u"child"));
  ASSERT_TRUE(parent && child);

  // |child| is not a stacking child of |parent|, so it has no 3D transformed
  // descendant.
  EXPECT_FALSE(parent->Has3DTransformedDescendant());
  EXPECT_FALSE(child->Has3DTransformedDescendant());
}

TEST(PaintLayerTest, Has3DTransformedGrandchildWithPreserve3d) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='parent' style='position:relative; z-index: 0'>
      <div id='child' style='transform-style: preserve-3d'>
        <div id='grandchild' style='transform: translateZ(1px)'>
        </div>
      </div>
    </div>
  )HTML");
  PaintLayerTree layers(document.View());
  const PaintLayer* parent = LayerOf(layers, document.Object(u"parent"));
  const PaintLayer* child = LayerOf(layers, document.Object(u"child"));
  const PaintLayer* grandchild =
      LayerOf(layers, document.Object(u"grandchild"));
  ASSERT_TRUE(parent && child && grandchild);

  EXPECT_TRUE(parent->Has3DTransformedDescendant());
  EXPECT_TRUE(child->Has3DTransformedDescendant());
  EXPECT_FALSE(grandchild->Has3DTransformedDescendant());
}

TEST(PaintLayerTest, ZOrderLists) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='context' style='position: relative; z-index: 0'>
      <div id='two' style='position: relative; z-index: 2'></div>
      <div id='minus' style='position: relative; z-index: -1'></div>
      <div id='auto' style='position: relative'>
        <div id='in_auto' style='position: relative; z-index: 1'></div>
      </div>
      <div id='clip' style='overflow: hidden'></div>
      <div id='one' style='position: relative; z-index: 1'></div>
      <div id='faded' style='opacity: 0.5'>
        <div id='in_faded' style='position: relative; z-index: 5'></div>
      </div>
    </div>
  )HTML");
  PaintLayerTree layers(document.View());
  const PaintLayer* context = LayerOf(layers, document.Object(u"context"));
  ASSERT_TRUE(context);

  const auto names = [](const std::vector<PaintLayer*>& list) {
    std::vector<std::string> result;
    for (const PaintLayer* layer : list) {
      result.push_back(Name(layer->GetLayoutObject().GetNode()));
    }
    return base::JoinString(result, " ");
  };
  // By z-index, and in the order of the tree for the same one. A stacked box
  // that starts no stacking context leaves those inside it to the context's
  // lists, and a box that is not stacked is in none.
  EXPECT_EQ(names(context->PosZOrderList()), "auto faded in_auto one two");
  EXPECT_EQ(names(context->NegZOrderList()), "minus");
  const PaintLayer* faded = LayerOf(layers, document.Object(u"faded"));
  ASSERT_TRUE(faded);
  EXPECT_EQ(names(faded->PosZOrderList()), "in_faded");
}

TEST(PaintLayerTest, HitTestWithStopNode) {
  const LaidOutDocument document(
      uR"HTML(
    <div id='hit' style='width: 100px; height: 100px;'>
      <div id='child' style='width:100px;height:100px'></div>
    </div>
    <div id='overlap' style='position:relative;top:-50px;width:100px;height:100px'></div>
  )HTML");
  const LayoutObject* hit = &document.Object(u"hit");

  // Regular hit test over 'child'
  EXPECT_EQ(HitTest(document, 50, 25), "child");
  // Same hit test, with stop node.
  EXPECT_EQ(HitTest(document, 50, 25, hit), "hit");
  // Regular hit test over 'overlap'
  EXPECT_EQ(HitTest(document, 50, 75), "overlap");
  // Same hit test, with stop node, should still hit 'overlap' because it's not
  // a descendant of 'hit'.
  EXPECT_EQ(HitTest(document, 50, 75, hit), "overlap");
}

TEST(PaintLayerTest, HitTestScrollbarUnderClip) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 50px; }</style>
    <div style="overflow: hidden; width: 200px; height: 100px">
      <div id="target" style="width: 200px; height: 200px; overflow: scroll">
        <!-- This relative div triggers crbug.com/1360860. -->
        <div style="position: relative"></div>
      </div>
    </div>
    <div id="below" style="height: 200px"></div>
  )HTML");

  // Hit the visible part of the vertical scrollbar.
  EXPECT_EQ(HitTest(document, 245, 100), "target");
  // Should not hit the hidden part of the vertical scrollbar, the hidden
  // horizontal scrollbar, or the hidden scroll corner.
  EXPECT_EQ(HitTest(document, 245, 200), "below");
  EXPECT_EQ(HitTest(document, 150, 245), "below");
  EXPECT_EQ(HitTest(document, 245, 245), "below");
}

TEST(PaintLayerTest, HitTestScrollbarsAndResizer) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0; }</style>
    <div id="scroller" style="overflow: scroll; width: 100px; height: 100px">
      <div id="content" style="height: 300px"></div>
    </div>
    <div id="resizer" style="overflow: hidden; resize: both; width: 100px;
                             height: 100px">
      <div id="inside" style="height: 300px"></div>
    </div>
  )HTML");

  // The scrollbars are the box's, and its content is beside them.
  EXPECT_EQ(HitTest(document, 50, 50), "content");
  EXPECT_EQ(HitTest(document, 95, 50), "scroller");
  EXPECT_EQ(HitTest(document, 50, 95), "scroller");
  EXPECT_EQ(HitTest(document, 95, 95), "scroller");
  // A box that can be resized and has no scrollbars takes hits in the corner
  // that its resizer is in.
  EXPECT_EQ(HitTest(document, 50, 150), "inside");
  EXPECT_EQ(HitTest(document, 95, 195), "resizer");
}

TEST(PaintLayerTest, HitTestPerspectiveBackfaceHiddenNotInverted) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div style="transform: translate3d(50px, 80px, 200px);
                transform-style: preserve-3d; perspective: 100px;">
      <div id="target" style="width: 100px; height: 100px; background: green;
                              backface-visibility: hidden"></div>
    </div>
  )HTML");

  EXPECT_EQ(HitTest(document, 49, 79), "body");
  EXPECT_EQ(HitTest(document, 50, 80), "target");
  EXPECT_EQ(HitTest(document, 149, 179), "target");
  EXPECT_EQ(HitTest(document, 150, 180), "html");
}

TEST(PaintLayerTest, HitTestTinyLayerUnderLargeScale) {
  const LaidOutDocument document(
      uR"HTML(
    <div id="target" style="width: 1px; height: 1px;
                            transform: scale(200); transform-origin: 0 0">
    </div>
  )HTML");

  // Before https://crrev.com/c/4250297,
  // HitTestingTransformState::BoundsOfMappedQuadInternal() might "randomly"
  // return an empty rect with some of the following hit test locations.
  // See https://crbug.com/1414042.
  for (float x = 50; x < 50.5; x += 0.001) {
    SCOPED_TRACE("x=" + std::to_string(x));
    EXPECT_EQ(HitTest(document, x, 50), "target");
  }
}

TEST(PaintLayerTest, HitTestLayerWith3DDescendantCrash) {
  const LaidOutDocument document(
      uR"HTML(
    <div id="target" style="transform: translate(0)">
      <div style="transform-style: preserve-3d; transform: rotateY(1deg)"></div>
    </div>
  )HTML");
  PaintLayerTree layers(document.View());
  PaintLayer* target = LayerOf(layers, document.Object(u"target"));
  ASSERT_TRUE(target);

  EXPECT_TRUE(target->Has3DTransformedDescendant());
  const HitTestLocation location;
  HitTestResult result(HitTestRequest(0), location);
  // This should not crash.
  target->HitTest(location, result,
                  PhysicalRect(PhysicalOffset(),
                               PhysicalSize(LayoutUnit(800), LayoutUnit(600))));
}

TEST(PaintLayerTest, HitTestStackingOrder) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div id='flow' style='height: 100px'></div>
    <div id='a' style='position: absolute; left: 0; top: 0; width: 100px;
                       height: 100px; z-index: 2'></div>
    <div id='b' style='position: absolute; left: 50px; top: 0; width: 100px;
                       height: 100px; z-index: 1'></div>
    <div id='neg' style='position: absolute; left: 0; top: 50px; width: 300px;
                         height: 100px; z-index: -1'></div>
    <div id='auto' style='position: absolute; left: 200px; top: 0;
                          width: 100px; height: 100px'></div>
  )HTML");

  EXPECT_EQ(HitTest(document, 75, 25), "a");
  EXPECT_EQ(HitTest(document, 125, 25), "b");
  EXPECT_EQ(HitTest(document, 250, 75), "auto");
  EXPECT_EQ(HitTest(document, 175, 75), "flow");
  // Below the boxes of the flow, which are over it.
  EXPECT_EQ(HitTest(document, 175, 125), "neg");
  // The view hits the document element where nothing else is.
  EXPECT_EQ(HitTest(document, 400, 300), "html");

  // The document element starts a stacking context, so that a layer below the
  // flow is still over it.
  EXPECT_EQ(ListHitTest(document, 75, 75), "a b flow body neg html #document");
}

TEST(PaintLayerTest, HitTestOrderOfItems) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0 }
      body > div { display: grid; position: relative; width: 50px;
                   height: 50px }
      body > div > div { grid-area: 1 / 1 }
      .layer { position: relative }
    </style>
    <div id='two'>
      <div id='a' class='layer' style='order: 1'></div>
      <div id='b' class='layer'></div>
    </div>
    <div id='three'>
      <div id='c' class='layer' style='order: 1'></div>
      <div id='d'><div><div><div class='layer'></div></div></div></div>
      <div id='e' class='layer'></div>
    </div>
    <div id='four'>
      <div id='f' class='layer' style='order: 1'></div>
      <div id='g'><div><div><div class='layer'></div></div></div></div>
      <div id='h' class='layer'></div>
      <div id='i' class='layer'></div>
    </div>
  )HTML");

  EXPECT_EQ(ListHitTest(document, 25, 25), "a b two body html #document");
  // The layer in `d`, which is no item, stands between the two others, and
  // Blink's sort does not get past it.
  EXPECT_EQ(ListHitTest(document, 25, 75), "e c d three body html #document");
  // It sorts four by merging two halves, and the second is before the first.
  EXPECT_EQ(ListHitTest(document, 25, 125), "f i h g four body html #document");
}

TEST(PaintLayerTest, HitTestFloats) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div id='block' style='height: 50px'>
      <div id='float' style='float: left; width: 50px; height: 30px'></div>
      <div id='after' style='height: 20px'></div>
    </div>
  )HTML");

  // A float is over the blocks of the flow beside it.
  EXPECT_EQ(HitTest(document, 10, 10), "float");
  EXPECT_EQ(HitTest(document, 100, 10), "after");
  EXPECT_EQ(HitTest(document, 10, 40), "block");
}

TEST(PaintLayerTest, HitTestOverflowClips) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div id='clip' style='overflow: hidden; width: 100px; height: 50px'>
      <div id='wide' style='width: 200px; height: 100px'></div>
    </div>
    <div id='positioned_clip' style='overflow: hidden; position: relative;
                                     width: 100px; height: 50px'>
      <div id='relative' style='position: relative; width: 200px;
                                height: 100px'></div>
    </div>
    <div id='margin' style='overflow: clip; overflow-clip-margin: 20px;
                            width: 100px; height: 50px; margin-top: 50px'>
      <div id='clipped' style='width: 200px; height: 100px'></div>
    </div>
  )HTML");

  EXPECT_EQ(HitTest(document, 50, 25), "wide");
  EXPECT_EQ(HitTest(document, 150, 25), "body");
  // A layer inside one that clips is clipped as its box is.
  EXPECT_EQ(HitTest(document, 50, 75), "relative");
  EXPECT_EQ(HitTest(document, 150, 75), "body");
  // The clip of overflow: clip is its margin farther out.
  EXPECT_EQ(HitTest(document, 110, 160), "clipped");
  EXPECT_EQ(HitTest(document, 130, 160), "body");
}

TEST(PaintLayerTest, HitTestOutsideClipOfLayer) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0 }
      body > div { width: 100px; height: 50px }
      body > div > div { width: 200px; height: 100px }
    </style>
    <div style='overflow: hidden; position: relative'>
      <div id='in_positioned'></div>
    </div>
    <div style='overflow: hidden; opacity: 0.5'>
      <div id='in_stacked'></div>
    </div>
    <div style='overflow-x: clip; position: relative'>
      <div id='in_x_clip'></div>
    </div>
    <div style='overflow: clip; overflow-clip-margin: 20px; margin-top: 50px;
                position: relative'>
      <div id='in_margin'></div>
    </div>
  )HTML");

  // What sticks out of a layer that clips it is hit only inside the clip, also
  // if it has no layer of its own.
  EXPECT_EQ(HitTest(document, 50, 25), "in_positioned");
  EXPECT_EQ(HitTest(document, 150, 25), "body");
  EXPECT_EQ(ListHitTest(document, 150, 25), "body html #document");
  EXPECT_EQ(HitTest(document, 50, 75), "in_stacked");
  EXPECT_EQ(HitTest(document, 150, 75), "body");
  // A clip along one axis lets it out along the other.
  EXPECT_EQ(HitTest(document, 150, 125), "body");
  EXPECT_EQ(HitTest(document, 50, 175), "in_x_clip");
  EXPECT_EQ(HitTest(document, 150, 175), "body");
  // The margin of overflow: clip lets it out so far.
  EXPECT_EQ(HitTest(document, 110, 225), "in_margin");
  EXPECT_EQ(HitTest(document, 130, 225), "body");
}

TEST(PaintLayerTest, HitTestNestedClips) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div style='position: absolute; left: 100px; top: 100px; width: 100px;
                height: 100px; overflow: hidden'>
      <div id='middle' style='position: relative; left: 20px; top: 20px;
                              width: 40px; height: 100px; border: 5px solid;
                              overflow: hidden'>
        <div id='flow'>
          <div style='position: relative; left: 10px; top: 10px; width: 100px;
                      height: 100px; overflow: hidden'>
            <div id='deep' style='position: relative; width: 200px;
                                  height: 200px'></div>
          </div>
        </div>
      </div>
    </div>
  )HTML");

  // Each clip counts where its own box is: the inner one from 135, the middle
  // one up to 165, inside its border, and the outer one up to 200.
  EXPECT_EQ(HitTest(document, 150, 150), "deep");
  EXPECT_EQ(HitTest(document, 134, 150), "flow");
  EXPECT_EQ(HitTest(document, 136, 150), "deep");
  EXPECT_EQ(HitTest(document, 164, 150), "deep");
  EXPECT_EQ(HitTest(document, 166, 150), "middle");
  EXPECT_EQ(HitTest(document, 150, 199), "deep");
  EXPECT_EQ(HitTest(document, 150, 201), "html");
}

TEST(PaintLayerTest, HitTestClipOfTransformedLayer) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0 }
      div { position: absolute; width: 50px; height: 50px }
    </style>
    <div id='moved' style='clip: rect(0px, 30px, 30px, 0px);
                           transform: translateX(100px)'></div>
    <div id='turned' style='clip: rect(0px, 50px, 10px, 0px); top: 100px;
                            transform: rotate(180deg)'></div>
  )HTML");

  // The clip of a box goes with its transform.
  EXPECT_EQ(HitTest(document, 10, 10), "html");
  EXPECT_EQ(HitTest(document, 110, 10), "moved");
  EXPECT_EQ(HitTest(document, 140, 10), "html");
  EXPECT_EQ(HitTest(document, 110, 40), "html");
  EXPECT_EQ(HitTest(document, 25, 105), "html");
  EXPECT_EQ(HitTest(document, 25, 145), "turned");
}

TEST(PaintLayerTest, HitTestClipOfFixedDescendants) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0 }
      #clip { position: absolute; clip: rect(0px, 30px, 30px, 0px);
              width: 200px; height: 200px }
      .fixed { position: fixed; width: 50px; height: 50px }
    </style>
    <div id='clip'>
      <div id='inside' class='fixed' style='left: 20px; top: 0'>
        <div id='in_fixed' style='position: relative; height: 10px'></div>
      </div>
      <div class='fixed' style='left: 100px; top: 0'></div>
    </div>
    <div style='position: absolute; top: 300px; width: 30px; height: 30px;
                overflow: hidden'>
      <div id='escapes' class='fixed' style='left: 100px; top: 300px'></div>
    </div>
  )HTML");

  // A `clip` applies to a fixed box inside it, though the viewport contains
  // that, and to what is in the fixed box.
  EXPECT_EQ(HitTest(document, 25, 20), "inside");
  EXPECT_EQ(HitTest(document, 40, 20), "html");
  EXPECT_EQ(HitTest(document, 25, 5), "in_fixed");
  EXPECT_EQ(HitTest(document, 40, 5), "html");
  EXPECT_EQ(HitTest(document, 110, 10), "html");
  // An overflow clip does not.
  EXPECT_EQ(HitTest(document, 110, 310), "escapes");
}

TEST(PaintLayerTest, HitTestScrolledContents) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0; height: 2000px }
      #flow, #layers { overflow: hidden; width: 100px; height: 100px }
      #layers { position: relative }
      #layers > div { position: relative }
      #flow > div, #layers > div { height: 40px }
      #fixed, #absolute { width: 50px; height: 50px; top: 0 }
      #fixed { position: fixed; left: 200px }
      #absolute { position: absolute; left: 300px }
    </style>
    <div id='flow'>
      <div id='flow1'></div><div id='flow2'></div>
      <div id='flow3'></div><div id='flow4'></div>
    </div>
    <div id='layers'>
      <div id='layer1'></div><div id='layer2'></div>
      <div id='layer3'></div><div id='layer4'></div>
    </div>
    <div id='fixed'></div>
    <div id='absolute'></div>
  )HTML");
  EXPECT_EQ(HitTest(document, 50, 95), "flow3");
  EXPECT_EQ(HitTest(document, 50, 105), "layer1");

  // What is in a scroller moves with it, whether or not it has a layer of its
  // own, and is hit only inside the scroller.
  document.ScrollTo(u"flow", 0, 50);
  document.ScrollTo(u"layers", 0, 50);
  EXPECT_EQ(HitTest(document, 50, 5), "flow2");
  EXPECT_EQ(HitTest(document, 50, 35), "flow3");
  EXPECT_EQ(HitTest(document, 50, 95), "flow4");
  EXPECT_EQ(ListHitTest(document, 50, 95), "flow4 flow body html #document");
  EXPECT_EQ(HitTest(document, 50, 105), "layer2");
  EXPECT_EQ(HitTest(document, 50, 195), "layer4");
  EXPECT_EQ(HitTest(document, 50, 205), "body");
  EXPECT_EQ(HitTest(document, 225, 25), "fixed");
  EXPECT_EQ(HitTest(document, 325, 25), "absolute");

  // So does all in the viewport, but for what is fixed.
  document.ScrollViewportTo(0, 60);
  EXPECT_EQ(HitTest(document, 50, 5), "flow3");
  EXPECT_EQ(HitTest(document, 50, 45), "layer2");
  EXPECT_EQ(HitTest(document, 225, 25), "fixed");
  EXPECT_EQ(HitTest(document, 325, 25), "body");
}

TEST(PaintLayerTest, HitTestBorderRadius) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div id='round' style='border-radius: 50px; width: 100px; height: 100px'>
    </div>
    <div id='clip' style='border-radius: 50px; overflow: hidden; width: 100px;
                          height: 100px'>
      <div id='inside' style='height: 100px'></div>
    </div>
    <div id='layer_clip' style='border-radius: 50px; overflow: hidden;
                                width: 100px; height: 100px'>
      <div id='relative' style='position: relative; height: 100px'></div>
    </div>
  )HTML");

  // Outside the curve of a corner is outside the box, and so is what clips at
  // it for what is inside, a box or a layer of its own.
  EXPECT_EQ(HitTest(document, 5, 5), "body");
  EXPECT_EQ(HitTest(document, 50, 50), "round");
  EXPECT_EQ(HitTest(document, 5, 105), "body");
  EXPECT_EQ(HitTest(document, 50, 150), "inside");
  EXPECT_EQ(HitTest(document, 5, 205), "body");
  EXPECT_EQ(HitTest(document, 50, 250), "relative");
}

TEST(PaintLayerTest, HitTestPointerEventsAndVisibility) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div id='parent' style='height: 40px'>
      <div id='none' style='pointer-events: none; height: 20px'>
        <div id='auto' style='pointer-events: auto; width: 50px;
                              height: 10px'></div>
      </div>
      <div id='hidden' style='visibility: hidden; height: 20px'>
        <div id='shown' style='visibility: visible; width: 50px;
                               height: 10px'></div>
      </div>
    </div>
    <div id='layer' style='position: relative; pointer-events: none;
                           height: 20px'></div>
    <div id='content' style='content-visibility: hidden; height: 20px'>
      <div style='height: 20px'></div>
    </div>
  )HTML");

  EXPECT_EQ(HitTest(document, 25, 5), "auto");
  EXPECT_EQ(HitTest(document, 75, 5), "parent");
  EXPECT_EQ(HitTest(document, 25, 25), "shown");
  EXPECT_EQ(HitTest(document, 75, 25), "parent");
  EXPECT_EQ(HitTest(document, 25, 45), "body");
  // What content-visibility hides is not laid out, and its element takes the
  // hit.
  EXPECT_EQ(HitTest(document, 25, 65), "content");
}

TEST(PaintLayerTest, HitTestTransforms) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div id='moved' style='transform: translate(100px, 10px); width: 50px;
                           height: 30px'></div>
    <div id='turned' style='transform: rotate(45deg); width: 100px;
                            height: 100px; margin: 50px'>
      <div id='in_turned' style='width: 50px; height: 50px'></div>
    </div>
  )HTML");

  EXPECT_EQ(HitTest(document, 10, 10), "body");
  EXPECT_EQ(HitTest(document, 110, 20), "moved");
  // The turned box's square is a diamond around its center, at 100,130.
  EXPECT_EQ(HitTest(document, 60, 90), "body");
  EXPECT_EQ(HitTest(document, 100, 70), "in_turned");
  EXPECT_EQ(HitTest(document, 100, 180), "turned");
}

TEST(PaintLayerTest, HitTestPseudoElement) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0 }
      #gen::before { content: ""; display: block; width: 40px; height: 20px }
    </style>
    <div id='gen' style='height: 40px'></div>
  )HTML");

  // The box of a pseudo-element hits it, and its element is the inner node,
  // which is what scripts see.
  const HitTestLocation location(gfx::PointF(10, 10));
  HitTestResult result(
      HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
      location);
  HitTestView(document.View(), location, result);
  ASSERT_TRUE(result.InnerPossiblyPseudoNode());
  EXPECT_EQ(result.InnerPossiblyPseudoNode()->GetPseudoId(), kPseudoIdBefore);
  EXPECT_EQ(result.InnerNode(), &document.ById(u"gen"));
  EXPECT_EQ(HitTest(document, 10, 30), "gen");
}

// Text takes the hits of the point over it, and a caret there is in it. The
// rest of its line hits the block of the line, whose caret is at its end.
TEST(PaintLayerTest, HitTestText) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div id='block' style='width: 300px'><span id='span'>text</span></div>
  )HTML");

  const gfx::RectF text =
      AbsoluteBoundingBoxRectF(*document.Object(u"span").SlowFirstChild());
  const float y = text.CenterPoint().y();
  EXPECT_EQ(HitTestNode(document, text.x() + 1, y).node, "#text");
  EXPECT_EQ(HitTestNode(document, text.x() + 1, y).position, "#text 0");
  EXPECT_EQ(HitTest(document, text.x() + 1, y), "span");
  EXPECT_EQ(HitTestNode(document, text.right() - 1, y).position, "#text 4");

  EXPECT_EQ(HitTestNode(document, 290, y).node, "block");
  EXPECT_EQ(HitTestNode(document, 290, y).position, "#text 4");
}

// The lines of a scroller move with what it scrolls, and so does the caret that
// a point gives.
TEST(PaintLayerTest, HitTestScrolledLines) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div id='lines' style='overflow: hidden; width: 300px; height: 20px;
                           line-height: 20px'><b id='first'>one</b><br><b
      id='second'>four</b></div>
  )HTML");
  EXPECT_EQ(HitTest(document, 1, 10), "first");

  document.ScrollTo(u"lines", 0, 20);
  const gfx::RectF text =
      AbsoluteBoundingBoxRectF(*document.Object(u"second").SlowFirstChild());
  EXPECT_EQ(HitTest(document, text.x() + 1, 10), "second");
  EXPECT_EQ(HitTestNode(document, text.x() + 1, 10).node, "#text");
  EXPECT_EQ(HitTestNode(document, text.x() + 1, 10).position, "#text 0");
  EXPECT_EQ(HitTestNode(document, text.right() - 1, 10).position, "#text 4");
  EXPECT_EQ(HitTestNode(document, 290, 10).node, "lines");
  EXPECT_EQ(HitTestNode(document, 290, 10).position, "#text 4");
}

// A sticky inline box stays where it is held as the lines around it move.
TEST(PaintLayerTest, HitTestStickyInlineBoxInScroller) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0; font-size: 0; line-height: 0 }
      i { display: inline-block; vertical-align: top; width: 30px;
          height: 10px }
    </style>
    <div id='scroller' style='overflow: hidden; width: 100px; height: 100px'>
      <div id='block' style='height: 300px'><span style='position: sticky;
        top: 20px'><i id='held'></i></span><i id='line'></i></div>
    </div>
  )HTML");
  EXPECT_EQ(HitTest(document, 15, 25), "held");
  EXPECT_EQ(HitTest(document, 45, 5), "line");

  document.ScrollTo(u"scroller", 0, 150);
  EXPECT_EQ(HitTest(document, 15, 25), "held");
  EXPECT_EQ(HitTest(document, 15, 5), "block");
  EXPECT_EQ(HitTest(document, 45, 5), "block");
}

// The padding of an inline box is its own, culled inline boxes are listed
// after what is in them, text that takes no hits leaves them to its line, and
// an inline box with a layer is hit where its position moved it.
TEST(PaintLayerTest, HitTestInlineBoxes) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 } div { width: 300px }</style>
    <div><span id='padded' style='padding: 0 20px'>x</span></div>
    <div id='lines'><b id='outer'><i id='inner'>text</i></b></div>
    <div id='under_none'><span id='none' style='pointer-events: none'>no</span>
    </div>
    <div id='under_lifted'><span id='lifted'
      style='position: relative; left: 100px'>lifted</span></div>
  )HTML");

  const gfx::RectF padded =
      AbsoluteBoundingBoxRectF(document.Object(u"padded"));
  EXPECT_EQ(HitTest(document, padded.x() + 5, padded.CenterPoint().y()),
            "padded");

  const gfx::PointF inner = CenterOf(document.Object(u"inner"));
  EXPECT_EQ(ListHitTest(document, inner.x(), inner.y()),
            "#text inner outer lines body html #document");

  const gfx::PointF none = CenterOf(document.Object(u"none"));
  EXPECT_EQ(HitTest(document, none.x(), none.y()), "under_none");

  const gfx::PointF lifted = CenterOf(document.Object(u"lifted"));
  EXPECT_EQ(HitTest(document, lifted.x(), lifted.y()), "lifted");
  EXPECT_EQ(HitTest(document, lifted.x() - 100, lifted.y()), "under_lifted");
}

// Beside a block in an inline box is still the inline box, and so is a block
// that stacks under it.
TEST(PaintLayerTest, HitTestBesideBlockInInline) {
  const LaidOutDocument document(
      uR"HTML(
    <style>
      body { margin: 0 }
      i div { width: 100px; height: 100px; margin-left: 50px }
    </style>
    <i id='around'><div id='block'></div></i>
    <i id='over'><div style='position: relative; z-index: -1'></div></i>
  )HTML");

  EXPECT_EQ(HitTest(document, 25, 50), "around");
  EXPECT_EQ(HitTest(document, 100, 50), "block");
  EXPECT_EQ(HitTest(document, 200, 50), "around");
  EXPECT_EQ(HitTest(document, 100, 150), "over");
}

// The ellipsis of a line is no part of the culled inline boxes around what it
// cuts, whose hits would come before those of the box that it is over.
TEST(PaintLayerTest, HitTestEllipsis) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div style='width: 100px; overflow: hidden; text-overflow: ellipsis'>
      <span><span id='cut' style='display: inline-block'
        >XXXXXXXXXXXXXXXXXXXX</span></span>
    </div>
  )HTML");

  const gfx::RectF cut = AbsoluteBoundingBoxRectF(document.Object(u"cut"));
  ASSERT_TRUE(cut.width() > 100);
  EXPECT_EQ(HitTest(document, cut.x() + 10, cut.CenterPoint().y()), "cut");
}

// An inline box that a line breaks has its round corners where it begins and
// ends, and square ones at the break.
TEST(PaintLayerTest, HitTestBorderRadiusOfBrokenInlineBox) {
  const LaidOutDocument document(
      uR"HTML(
    <style>body { margin: 0 }</style>
    <div id='lines'><span id='round' style='padding: 20px; font-size: 40px;
      line-height: 120px; border-radius: 40px'>one<br>two</span></div>
  )HTML");

  std::vector<gfx::QuadF> quads;
  AbsoluteQuads(document.Object(u"round"), quads);
  ASSERT_EQ(quads.size(), 2u);
  const gfx::RectF first = quads[0].BoundingBox();
  const gfx::RectF last = quads[1].BoundingBox();
  EXPECT_EQ(HitTest(document, first.x() + 5, first.y() + 5), "lines");
  EXPECT_EQ(HitTest(document, first.x() + 5, first.bottom() - 5), "lines");
  EXPECT_EQ(HitTest(document, first.right() - 5, first.y() + 5), "round");
  EXPECT_EQ(HitTest(document, first.right() - 5, first.bottom() - 5), "round");
  EXPECT_EQ(HitTest(document, last.x() + 5, last.y() + 5), "round");
  EXPECT_EQ(HitTest(document, last.x() + 5, last.bottom() - 5), "round");
  EXPECT_EQ(HitTest(document, last.right() - 5, last.y() + 5), "lines");
  EXPECT_EQ(HitTest(document, last.right() - 5, last.bottom() - 5), "lines");
}

}  // namespace mitto
