// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's own unit tests of where a mouse event is and of a pen's angles, and
// what no script can make an event do: the keys and buttons that a simulated
// click takes from the event that it stands for, and the disabled form
// control that ends the path of a person's click. What scripts see of the
// classes is the Page tests' (tests/test_page_ui_events.py).
//
// Upstream: third_party/blink/renderer/core/events/mouse_event_test.cc
// Upstream: third_party/blink/renderer/core/events/pointer_event_util_test.cc

#include <stdint.h>

#include <cmath>
#include <limits>
#include <numbers>
#include <string>

#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pointer_event.h"
#include "mitto/dom/pointer_event_util.h"
#include "mitto/dom/ui_event.h"
#include "mitto/dom/ui_event_with_key_state.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/dom/dom_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

constexpr double kPiOverTwoDouble = std::numbers::pi / 2.0;
constexpr double kTwoPiDouble = std::numbers::pi * 2.0;

constexpr double kMinInt = std::numeric_limits<int>::min();
constexpr double kMaxInt = std::numeric_limits<int>::max();
constexpr double kLowest = std::numeric_limits<double>::lowest();
constexpr double kMax = std::numeric_limits<double>::max();

TEST(MouseEventTest, ScreenClientPagePosition) {
  const TestIsolate isolate;
  struct Case {
    double input;
    double expected;
  };
  const Case kCases[] = {
      {kMinInt, kMinInt},
      {kMinInt - 1.55, kMinInt - 2.0},
      {kMaxInt, kMaxInt},
      {kMaxInt + 1.55, kMaxInt + 1.0},
      {kLowest, std::ceil(kLowest)},
      {kLowest + 1.45, std::ceil(kLowest + 1.45)},
      {kMax, std::floor(kMax)},
      {kMax - 1.45, std::floor(kMax - 1.45)},
  };
  for (const Case& test : kCases) {
    bindings::MouseEventInit init;
    init.screen_x = test.input;
    init.screen_y = test.input;
    init.client_x = test.input;
    init.client_y = test.input;
    const cppgc::Persistent<MouseEvent> event(MouseEvent::Create(u"", init));
    EXPECT_EQ(event->ClientX(), test.expected);
    EXPECT_EQ(event->ClientY(), test.expected);
    EXPECT_EQ(event->ScreenX(), test.expected);
    EXPECT_EQ(event->ScreenY(), test.expected);
    EXPECT_EQ(event->PageX(), test.expected);
    EXPECT_EQ(event->PageY(), test.expected);
  }
}

TEST(MouseEventTest, LayerPosition) {
  const TestIsolate isolate;
  struct Case {
    double input;
    int expected;
  };
  constexpr int kMinLayer = std::numeric_limits<int>::min();
  constexpr int kMaxLayer = std::numeric_limits<int>::max();
  const Case kCases[] = {
      {kMinInt, kMinLayer}, {kMinInt - 1.45, kMinLayer},
      {kMaxInt, kMaxLayer}, {kMaxInt + 1.45, kMaxLayer},
      {kLowest, kMinLayer}, {kLowest + 1.45, kMinLayer},
      {kMax, kMaxLayer},    {kMax - 1.45, kMaxLayer},
  };
  for (const Case& test : kCases) {
    bindings::MouseEventInit init;
    init.client_x = test.input;
    init.client_y = test.input;
    const cppgc::Persistent<MouseEvent> event(
        MouseEvent::Create(u"mousedown", init));
    EXPECT_EQ(event->LayerX(), test.expected);
    EXPECT_EQ(event->LayerY(), test.expected);
  }
}

// The layer place of a mousedown at 0,0 whose target is `id`, once the document
// is laid out, which asking for the element's place does.
std::string LayerPlaceIn(const BoxedDocument& document, const char16_t* id) {
  document.Place(id);
  const cppgc::Persistent<MouseEvent> event(
      MouseEvent::Create(u"mousedown", bindings::MouseEventInit()));
  event->SetTarget(&document.ById(id));
  return base::NumberToString(event->LayerX()) + "," +
         base::NumberToString(event->LayerY());
}

TEST(MouseEventTest, LayerXYWithTransform) {
  const BoxedDocument document(
      uR"HTML(
        <style>
          div { width: 100px; height: 100px; transform-origin: 0 0; }
        </style>
        <div id="target" style="transform: scale(2);padding: 10px">
          <div id="target" style="transform: scale(2);" >
            <div id="inner" style="background: lightblue"></div>
          </div>
        </div>
        )HTML");
  EXPECT_EQ(LayerPlaceIn(document, u"inner"), "-28,-28");
}

TEST(PointerEventUtilTest, AzimuthInValidRange) {
  const double kCases[][2] = {
      {0, 0},
      {kPiOverTwoDouble, kPiOverTwoDouble},
      {std::numbers::pi, std::numbers::pi},
      {3 * kPiOverTwoDouble, 3 * kPiOverTwoDouble},
      {kTwoPiDouble, kTwoPiDouble},
      {3 * std::numbers::pi, std::numbers::pi},
      {5.0 * kPiOverTwoDouble, kPiOverTwoDouble},
  };
  for (const auto& [angle, expected] : kCases) {
    EXPECT_DOUBLE_EQ(PointerEventUtil::TransformToAzimuthInValidRange(angle),
                     expected);
  }
}

TEST(PointerEventUtilTest, AltitudeInValidRange) {
  const double kCases[][2] = {
      {0, 0},
      {kPiOverTwoDouble, kPiOverTwoDouble},
      {std::numbers::pi, kPiOverTwoDouble},
      {3 * kPiOverTwoDouble, kPiOverTwoDouble},
      {kTwoPiDouble, kPiOverTwoDouble},
  };
  for (const auto& [angle, expected] : kCases) {
    EXPECT_DOUBLE_EQ(PointerEventUtil::TransformToAltitudeInValidRange(angle),
                     expected);
  }
}

TEST(PointerEventUtilTest, TiltInValidRange) {
  const int32_t kCases[][2] = {
      {0, 0},   {45, 45},  {90, 90},  {135, -45},
      {180, 0}, {225, 45}, {270, 90}, {360, 0},
  };
  for (const auto& [angle, expected] : kCases) {
    EXPECT_EQ(PointerEventUtil::TransformToTiltInValidRange(angle), expected);
  }
}

TEST(UIEventWithKeyStateTest, ModifiersGoThroughAnInitDictionary) {
  const TestIsolate isolate;
  constexpr uint32_t kKeys[] = {
      WebInputEvent::kShiftKey,     WebInputEvent::kControlKey,
      WebInputEvent::kAltKey,       WebInputEvent::kMetaKey,
      WebInputEvent::kAltGrKey,     WebInputEvent::kFnKey,
      WebInputEvent::kCapsLockOn,   WebInputEvent::kNumLockOn,
      WebInputEvent::kScrollLockOn, WebInputEvent::kSymbolKey,
  };
  for (const uint32_t key : kKeys) {
    bindings::KeyboardEventInit init;
    UIEventWithKeyState::SetFromWebInputEventModifiers(init, key);
    const cppgc::Persistent<KeyboardEvent> event(
        KeyboardEvent::Create(u"keydown", init));
    EXPECT_EQ(event->GetModifiers(), key);
  }
}

TEST(MouseEventTest, ButtonsAreAmongTheModifiers) {
  const TestIsolate isolate;
  for (uint16_t buttons = 0; buttons < 32; ++buttons) {
    bindings::MouseEventInit init;
    init.buttons = buttons;
    const cppgc::Persistent<MouseEvent> event(
        MouseEvent::Create(u"mousedown", init));
    EXPECT_EQ(
        MouseEvent::WebInputEventModifiersToButtons(event->GetModifiers()),
        buttons);
  }
}

TEST(UIEventWithKeyStateTest, IsFoundAlongTheUnderlyingEvents) {
  const TestIsolate isolate;
  bindings::KeyboardEventInit init;
  init.shift_key = true;
  const cppgc::Persistent<KeyboardEvent> key(
      KeyboardEvent::Create(u"keydown", init));
  const cppgc::Persistent<UIEvent> activate(
      UIEvent::Create(u"DOMActivate", bindings::UIEventInit()));
  activate->SetUnderlyingEvent(key.Get());
  const cppgc::Persistent<Event> submit(
      Event::Create(u"submit", bindings::EventInit()));
  submit->SetUnderlyingEvent(activate.Get());

  const UIEventWithKeyState* const found = FindEventWithKeyState(submit.Get());
  ASSERT_TRUE(found == key.Get());
  EXPECT_TRUE(found->ShiftKey());
  EXPECT_FALSE(FindEventWithKeyState(nullptr));
}

TEST(PointerEventTest, OnlyAClickAndItsKinIsAMouseEvent) {
  const TestIsolate isolate;
  const auto is_mouse_event = [](const char16_t* type) {
    const cppgc::Persistent<PointerEvent> event(
        PointerEvent::Create(type, bindings::PointerEventInit()));
    EXPECT_TRUE(event->IsPointerEvent());
    EXPECT_TRUE(event->IsUIEvent());
    return event->IsMouseEvent();
  };
  EXPECT_TRUE(is_mouse_event(u"click"));
  EXPECT_TRUE(is_mouse_event(u"auxclick"));
  EXPECT_TRUE(is_mouse_event(u"contextmenu"));
  EXPECT_FALSE(is_mouse_event(u"pointerdown"));
  EXPECT_FALSE(is_mouse_event(u"mousedown"));
}

TEST(EventPathTest, StopsAtADisabledFormControl) {
  const TestDocument document(
      u"<!DOCTYPE html><div><button disabled><b id=in></b></button>"
      u"<button><b id=out></b></button></div>");
  const auto path_of = [&document](const char16_t* id) {
    const cppgc::Persistent<MouseEvent> event(
        MouseEvent::Create(u"mousedown", bindings::MouseEventInit()));
    event->InitEventPath(document.ById(id));
    const size_t whole = event->GetEventPath()->size();
    event->GetEventPath()->AdjustForDisabledFormControl();
    return base::NumberToString(whole) + " " +
           base::NumberToString(event->GetEventPath()->size());
  };
  // The element, the button, the div, the body, the html element and the
  // document.
  EXPECT_EQ(path_of(u"in"), "6 1");
  EXPECT_EQ(path_of(u"out"), "6 6");
}

}  // namespace

}  // namespace mitto
