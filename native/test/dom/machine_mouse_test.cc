// What a Machine's mouse makes of the places that it goes through, as the
// Baselines of input in tests/baselines show Chrome's events to follow Windows'
// messages.

#include "mitto/dom/machine_mouse.h"

#include <stdint.h>

#include <cmath>
#include <string>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/page_messages.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

namespace {

constexpr uint64_t kWindow = 1;
constexpr uint64_t kPopup = 2;

// The Machine whose mouse the Baselines hold, at a scale of 2: its window is at
// 10,10 and its viewport, inside borders of 13 pixels of the display, ends 13
// above the window's end.
PageStart StartOf(double scale) {
  PageStart start;
  start.scale = scale;
  start.window_state = WindowState::kNormal;
  start.window_x = 10;
  start.window_y = 10;
  start.window_width = 1100;
  start.window_height = 804;
  start.viewport_width = 1087;
  start.viewport_height = 711;
  return start;
}

// To a hundredth, as a place is of single precision.
std::string Text(const gfx::PointF& point) {
  const auto text = [](float value) {
    return base::NumberToString(std::round(value * 100.0) / 100);
  };
  return base::StrCat({text(point.x()), ",", text(point.y())});
}

// The events of a move, such as "1 move 40,60": each one's window, its type,
// its place in the pixels of the display, and whether it comes twice.
std::string Move(MachineMouse& mouse,
                 uint64_t window,
                 int x,
                 int y,
                 uint32_t modifiers = 0) {
  std::string text;
  for (const MachineMouse::Report& report :
       mouse.Move(window, gfx::Point(x, y), modifiers)) {
    base::StrAppend(
        &text,
        {text.empty() ? "" : ", ", base::NumberToString(report.window),
         report.event.type == WebMouseEvent::Type::kMouseLeave ? " leave "
                                                               : " move ",
         Text(report.event.position_in_widget),
         report.comes_twice ? " twice" : ""});
  }
  return text;
}

TEST(MachineMouseTest, OnlyMovesToAnotherCssPixel) {
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(2)));
  // The mouse comes in and moves there with one message.
  EXPECT_EQ(Move(mouse, kWindow, 40, 60), "1 move 40,60 twice");
  EXPECT_EQ(Move(mouse, kWindow, 41, 61), "");
  EXPECT_EQ(Move(mouse, kWindow, 42, 61), "1 move 42,61");
  EXPECT_EQ(Move(mouse, kWindow, 41, 61), "1 move 41,61");
}

TEST(MachineMouseTest, LeavesTheViewport) {
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(2)));
  EXPECT_EQ(Move(mouse, kWindow, -1, 5), "");
  Move(mouse, kWindow, 2173, 1421);
  EXPECT_EQ(Move(mouse, kWindow, 2174, 1421), "1 leave 2174,1421");
  EXPECT_EQ(Move(mouse, kWindow, 2174, 1422), "");
  // Back in the pixel that it last moved in, it comes in alone.
  EXPECT_EQ(Move(mouse, kWindow, 2172, 1420), "1 move 2172,1420");
  EXPECT_EQ(Move(mouse, kWindow, 10, -1), "1 leave 10,-1");
}

TEST(MachineMouseTest, GoesToAnotherWindow) {
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(1)));
  Move(mouse, kWindow, 5, 5);
  EXPECT_EQ(Move(mouse, kPopup, 7, 8), "1 leave 7,8, 2 move 7,8 twice");
  // The popup closes with the mouse in it, so nothing leaves it.
  mouse.OnWindowClosed(kPopup);
  EXPECT_EQ(Move(mouse, kWindow, 5, 5), "1 move 5,5");
}

TEST(MachineMouseTest, IsAtAPlaceOnTheScreen) {
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(2)));
  EXPECT_EQ(Text(mouse.Move(kWindow, gfx::Point(121, 60), 0)[0]
                     .event.position_in_screen),
            "77,126.5");

  PageStart maximised = StartOf(1.25);
  maximised.window_state = WindowState::kMaximised;
  maximised.window_x = 0;
  maximised.window_y = 0;
  maximised.window_width = 1536;
  maximised.window_height = 816;
  maximised.viewport_width = 1536;
  maximised.viewport_height = 730;
  mouse.SetDisplay(MachineMouse::Display::Of(maximised));
  // 107.5 pixels of the display, which is no whole one, over the viewport.
  EXPECT_EQ(Text(mouse.Move(kPopup, gfx::Point(10, 10), 0)[0]
                     .event.position_in_screen),
            "8,94.4");
}

TEST(MachineMouseTest, HasTheKeysAndNoButton) {
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(1)));
  const std::vector<MachineMouse::Report> reports =
      mouse.Move(kWindow, gfx::Point(3, 4), WebInputEvent::kShiftKey);
  EXPECT_EQ(reports.size(), 1u);
  EXPECT_EQ(reports[0].event.modifiers, uint32_t{WebInputEvent::kShiftKey});
  EXPECT_TRUE(reports[0].event.button ==
              WebPointerProperties::Button::kNoButton);
  EXPECT_FALSE(reports[0].event.IsFake());
}

}  // namespace

}  // namespace mitto
