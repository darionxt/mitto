// What a Machine's mouse makes of the places that it goes through, as the
// Baselines of input in tests/baselines show Chrome's events to follow Windows'
// messages.

#include "mitto/dom/machine_mouse.h"

#include <stdint.h>

#include <cmath>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/web_mouse_wheel_event.h"
#include "mitto/page_messages.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d.h"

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

std::string_view Name(WebMouseEvent::Type type) {
  switch (type) {
    case WebMouseEvent::Type::kMouseDown:
      return " down ";
    case WebMouseEvent::Type::kMouseUp:
      return " up ";
    case WebMouseEvent::Type::kMouseMove:
      return " move ";
    case WebMouseEvent::Type::kMouseLeave:
      return " leave ";
  }
}

// The events of `reports`, such as "1 move 40,60": each one's window, its type,
// its place in the pixels of the display, and whether it comes twice.
std::string Text(const std::vector<MachineMouse::Report>& reports) {
  std::string text;
  for (const MachineMouse::Report& report : reports) {
    base::StrAppend(
        &text, {text.empty() ? "" : ", ", base::NumberToString(report.window),
                Name(report.event.type), Text(report.event.position_in_widget),
                report.comes_twice ? " twice" : ""});
  }
  return text;
}

std::string Move(MachineMouse& mouse,
                 uint64_t window,
                 int x,
                 int y,
                 uint32_t modifiers = 0) {
  return Text(mouse.Move(window, gfx::Point(x, y), modifiers));
}

// Presses `button`, lets it go and returns the press's click count, which has
// to be the release's too.
int Click(MachineMouse& mouse, MachineMouse::Button button, uint32_t keys = 0) {
  const int count = mouse.Press(button, keys)[0].event.click_count;
  EXPECT_EQ(mouse.Release(button, keys)[0].event.click_count, count);
  return count;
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

TEST(MachineMouseTest, SaysWhereItIsInAWindow) {
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(1.5)));
  // A viewport of 1630.5 by 1066.5 pixels has a part of the last ones.
  EXPECT_TRUE(mouse.ViewportInPixels() == gfx::Size(1631, 1067));
  EXPECT_TRUE(!mouse.PlaceIn(kWindow));
  Move(mouse, kWindow, 40, 60);
  EXPECT_TRUE(mouse.PlaceIn(kWindow) == gfx::Point(40, 60));
  EXPECT_TRUE(!mouse.PlaceIn(kPopup));
  Move(mouse, kWindow, -1, 60);
  EXPECT_TRUE(!mouse.PlaceIn(kWindow));
}

TEST(MachineMouseTest, IsAtAPlaceOnTheScreen) {
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(2)));
  // The bars are 87 DIPs high, as at a scale of 1. The Baseline of a drag shows
  // where the viewport starts, as its dragend is at a whole DIP of the screen:
  // half a one to the left of the mouse, and in the line of the mouse.
  EXPECT_EQ(Text(mouse.Move(kWindow, gfx::Point(121, 60), 0)[0]
                     .event.position_in_screen),
            "77,127");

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

TEST(MachineMouseTest, TurnsTheWheelByNotches) {
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(2)));
  EXPECT_FALSE(mouse.IsIn(kWindow));
  Move(mouse, kWindow, 40, 60);
  EXPECT_TRUE(mouse.IsIn(kWindow));
  EXPECT_FALSE(mouse.IsIn(kPopup));

  // A notch down and a half one to the left, in the pixels of the display and
  // with WebKit's signs.
  const std::vector<WebMouseWheelEvent> events =
      mouse.Turn(gfx::Vector2d(-60, 120), WebInputEvent::kShiftKey);
  EXPECT_EQ(events.size(), 2u);
  EXPECT_EQ(events[0].delta_x, 0.f);
  EXPECT_EQ(events[0].delta_y, -200.f);
  EXPECT_EQ(events[0].wheel_ticks_y, -2.f);
  EXPECT_EQ(events[1].delta_x, 100.f);
  EXPECT_EQ(events[1].delta_y, 0.f);
  EXPECT_EQ(events[1].wheel_ticks_x, 1.f);
  for (const WebMouseWheelEvent& event : events) {
    EXPECT_EQ(event.modifiers, uint32_t{WebInputEvent::kShiftKey});
    EXPECT_EQ(Text(event.position_in_widget), "40,60");
    EXPECT_FALSE(event.is_precise);
  }
}

TEST(MachineMouseTest, TurnsTheWheelByPixels) {
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(2)));
  Move(mouse, kWindow, 40, 60);
  const WebMouseWheelEvent event = mouse.TurnByPixels(gfx::Vector2d(7, -30), 0);
  EXPECT_EQ(event.delta_x, -14.f);
  EXPECT_EQ(event.delta_y, 60.f);
  EXPECT_EQ(event.wheel_ticks_x, -2.f);
  EXPECT_EQ(event.wheel_ticks_y, 2.f);
  EXPECT_TRUE(event.is_precise);
}

TEST(MachineMouseTest, KeepsTheWindowThatAButtonWentDownIn) {
  using enum MachineMouse::Button;
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(2)));
  Move(mouse, kWindow, 40, 60);
  EXPECT_FALSE(mouse.IsDown(kLeft));
  EXPECT_EQ(Text(mouse.Press(kLeft, 0)), "1 down 40,60");
  EXPECT_TRUE(mouse.IsDown(kLeft));
  // Each move goes on, also one in the same CSS pixel, out of the viewport and
  // in another window.
  EXPECT_EQ(Move(mouse, kWindow, 41, 60), "1 move 41,60");
  EXPECT_EQ(Move(mouse, kWindow, 41, 60), "1 move 41,60");
  EXPECT_EQ(Move(mouse, kWindow, -10, 60), "1 move -10,60");
  EXPECT_EQ(Move(mouse, kPopup, 10, 60), "1 move 10,60");
  EXPECT_EQ(Text(mouse.Press(kRight, 0)), "1 down 10,60");
  EXPECT_EQ(Text(mouse.Release(kLeft, 0)), "1 up 10,60");
  EXPECT_EQ(Move(mouse, kWindow, -10, 60), "1 move -10,60");
  // It leaves once no button holds it.
  EXPECT_EQ(Text(mouse.Release(kRight, 0)), "1 up -10,60, 1 leave -10,60");
  EXPECT_FALSE(mouse.window().has_value());
}

TEST(MachineMouseTest, HasTheButtonsThatAreDown) {
  using enum MachineMouse::Button;
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(1)));
  Move(mouse, kWindow, 40, 60);
  const auto expect_buttons = [](const MachineMouse::Report& report,
                                 MachineMouse::Button button,
                                 uint32_t modifiers) {
    EXPECT_TRUE(report.event.button == button);
    EXPECT_EQ(report.event.modifiers, modifiers);
  };
  constexpr uint32_t kControl = WebInputEvent::kControlKey;
  expect_buttons(mouse.Press(kLeft, kControl)[0], kLeft,
                 kControl | WebInputEvent::kLeftButtonDown);
  expect_buttons(
      mouse.Press(kRight, 0)[0], kRight,
      WebInputEvent::kLeftButtonDown | WebInputEvent::kRightButtonDown);
  expect_buttons(
      mouse.Move(kWindow, gfx::Point(41, 60), 0)[0], kRight,
      WebInputEvent::kLeftButtonDown | WebInputEvent::kRightButtonDown);
  expect_buttons(mouse.Release(kRight, 0)[0], kRight,
                 WebInputEvent::kLeftButtonDown);
  expect_buttons(mouse.Move(kWindow, gfx::Point(42, 60), 0)[0], kLeft,
                 WebInputEvent::kLeftButtonDown);
  expect_buttons(mouse.Release(kLeft, 0)[0], kLeft, 0);
  expect_buttons(mouse.Move(kWindow, gfx::Point(43, 60), 0)[0], kNoButton, 0);
}

TEST(MachineMouseTest, CountsClicksOnOnePlace) {
  using enum MachineMouse::Button;
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(2)));
  Move(mouse, kWindow, 40, 60);
  EXPECT_EQ(Click(mouse, kLeft), 1);
  // Two pixels of the display away at most, which is one CSS pixel here.
  Move(mouse, kWindow, 42, 58);
  EXPECT_EQ(Click(mouse, kLeft), 2);
  EXPECT_EQ(Click(mouse, kLeft), 3);
  EXPECT_EQ(Click(mouse, kLeft), 4);
  // So far from the first click, whose place counts, not the last one's.
  Move(mouse, kWindow, 43, 58);
  EXPECT_EQ(Click(mouse, kLeft), 1);
  // With another button it is a first one too, but not with another key.
  EXPECT_EQ(Click(mouse, kRight), 1);
  EXPECT_EQ(Click(mouse, kRight, WebInputEvent::kShiftKey), 2);
  // A move away and back ends the clicks in a row.
  Move(mouse, kWindow, 80, 58);
  Move(mouse, kWindow, 43, 58);
  EXPECT_EQ(Click(mouse, kRight), 1);
  // A drag leaves none.
  mouse.Press(kLeft, 0);
  Move(mouse, kWindow, 80, 58);
  EXPECT_EQ(mouse.Release(kLeft, 0)[0].event.click_count, 0);
}

TEST(MachineMouseTest, SaysAgainWhereItIsAfterAButton) {
  using enum MachineMouse::Button;
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(2)));
  Move(mouse, kWindow, 40, 60);
  EXPECT_FALSE(mouse.NeedsSettling());
  mouse.Press(kLeft, 0);
  EXPECT_TRUE(mouse.NeedsSettling());
  EXPECT_EQ(Text(mouse.Settle(0)), "1 move 40,60");
  EXPECT_FALSE(mouse.NeedsSettling());
  // Without a button only in another pixel than that of the last move without
  // one.
  mouse.Release(kLeft, 0);
  EXPECT_TRUE(mouse.NeedsSettling());
  EXPECT_EQ(Text(mouse.Settle(0)), "");
  // A second press on the place has none.
  mouse.Press(kLeft, 0);
  EXPECT_FALSE(mouse.NeedsSettling());
  Move(mouse, kWindow, 80, 60);
  mouse.Release(kLeft, 0);
  EXPECT_EQ(Text(mouse.Settle(0)), "1 move 80,60");
  // A move comes first.
  mouse.Press(kLeft, 0);
  Move(mouse, kWindow, 81, 60);
  EXPECT_FALSE(mouse.NeedsSettling());
  EXPECT_EQ(Text(mouse.Settle(0)), "");
}

TEST(MachineMouseTest, KeepsAButtonAsItsWindowCloses) {
  using enum MachineMouse::Button;
  MachineMouse mouse;
  mouse.SetDisplay(MachineMouse::Display::Of(StartOf(1)));
  Move(mouse, kPopup, 5, 5);
  mouse.Press(kLeft, 0);
  mouse.OnWindowClosed(kPopup);
  EXPECT_TRUE(mouse.IsDown(kLeft));
  EXPECT_EQ(Move(mouse, kWindow, 6, 6), "1 move 6,6");
  EXPECT_EQ(Text(mouse.Release(kLeft, 0)), "1 up 6,6");
  mouse.Press(kLeft, 0);
  mouse.OnWindowClosed(kWindow);
  EXPECT_EQ(Text(mouse.Release(kLeft, 0)), "");
  EXPECT_FALSE(mouse.IsDown(kLeft));
}

}  // namespace

}  // namespace mitto
