// What it costs a page to be told of layout shifts, which is nothing for one
// that never asks, and how a box that takes another one's place stands for it.
// tests/test_page_layout_shift.py has the shifts themselves.

#include <stddef.h>

#include <optional>
#include <string>

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_shift_tracker.h"
#include "mitto/dom/node.h"
#include "mitto/layout/ink_overflow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_shifts.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/test/dom/shown_document.h"
#include "mitto/test/dom/test_event_loop.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/rect_f.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

// Counts what moved, and keeps the last of it.
class ShiftClient final : public LayoutShifts::Client {
  CPPGC_STACK_ALLOCATED();

 public:
  void DidShift(const LayoutObject& object,
                const gfx::RectF& visible_old_rect,
                const gfx::RectF& visible_new_rect,
                float distance) override {
    ++count_;
    distance_ = distance;
  }

  size_t count() const { return count_; }
  float distance() const { return distance_; }

 private:
  size_t count_ = 0;
  float distance_ = 0;
};

// How many boxes and texts moved since the last look at `document`.
size_t Look(const ShownDocument& document,
            LayoutShifts& shifts,
            float* distance = nullptr) {
  (*document).UpdateStyleAndLayout();
  InkOverflow ink_overflow;
  PaintProperties paint_properties;
  ShiftClient client;
  shifts.Look(*(*document).GetLayoutView(), paint_properties, ink_overflow,
              client);
  if (distance) {
    *distance = client.distance();
  }
  return client.count();
}

}  // namespace

TEST(LayoutShiftTest, NobodyAsks) {
  ShownDocument document(u"<body><p id=a>A</p>");
  const TestEventLoop loop;
  (*document).RenderBlockingResourceUnblocked();
  document.RunFrame();
  LayoutShiftTracker* const tracker = (*document).GetLayoutShiftTracker();
  ASSERT_TRUE(tracker);
  EXPECT_FALSE(tracker->GetShifts());

  // No frame comes for shifts alone.
  document.SetStyle(u"a", u"margin-top: 50px");
  EXPECT_FALSE(document.WaitsForFrame());
}

TEST(LayoutShiftTest, Moves) {
  const ShownDocument document(
      u"<body style='margin: 0'><div id=a style='height: 10px'></div>"
      u"<div id=b style='height: 10px; background: red'></div>"
      u"<div id=c style='height: 10px; background: red'></div>");
  LayoutShifts shifts;
  EXPECT_EQ(Look(document, shifts), 0u);
  EXPECT_EQ(Look(document, shifts), 0u);

  document.SetStyle(u"a", u"height: 40px");
  float distance = 0;
  EXPECT_EQ(Look(document, shifts, &distance), 2u);
  EXPECT_EQ(distance, 30.0f);
  EXPECT_EQ(Look(document, shifts), 0u);
}

// A box that takes another one's place moved if that one was elsewhere.
TEST(LayoutShiftTest, AnotherBoxOfTheSameNode) {
  const ShownDocument document(
      u"<body style='margin: 0'><div id=a style='height: 10px'></div>"
      u"<div id=b style='height: 10px; background: red'></div>");
  const Element& b = document.ById(u"b");
  LayoutShifts shifts;
  Look(document, shifts);
  const LayoutObject& old_box = *b.GetLayoutObject();
  const std::optional<LayoutShifts::Geometry> geometry =
      shifts.GeometryOf(old_box);
  ASSERT_TRUE(geometry.has_value());

  document.SetStyle(u"a", u"height: 40px");
  document.SetStyle(u"b", u"display: grid; height: 10px; background: red");
  (*document).UpdateStyleAndLayoutTree();
  const LayoutObject& new_box = *b.GetLayoutObject();
  ASSERT_TRUE(&new_box != &old_box);
  EXPECT_FALSE(shifts.GeometryOf(new_box).has_value());
  shifts.SetGeometry(new_box, *geometry);
  float distance = 0;
  EXPECT_EQ(Look(document, shifts, &distance), 1u);
  EXPECT_EQ(distance, 30.0f);

  // One that nothing is told of is new, and moved from nowhere.
  document.SetStyle(u"a", u"height: 80px");
  document.SetStyle(u"b", u"display: block; height: 10px; background: red");
  EXPECT_EQ(Look(document, shifts), 0u);
}

}  // namespace mitto
