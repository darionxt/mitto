// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/timing/window_performance_test.cc

#include "mitto/dom/responsiveness_metrics.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/performance_event_timing.h"
#include "mitto/test/dom/dom_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

struct TestEvent {
  std::u16string_view type;
  std::optional<int32_t> key_code;
  std::optional<int32_t> pointer_id;
};

TestEvent Key(std::u16string_view type, int32_t key_code) {
  return {.type = type, .key_code = key_code};
}

TestEvent Pointer(std::u16string_view type, int32_t pointer_id) {
  return {.type = type, .pointer_id = pointer_id};
}

TestEvent Other(std::u16string_view type) {
  return {.type = type};
}

// The metrics, on the heap that their entries are on.
class HeldMetrics final : public cppgc::GarbageCollected<HeldMetrics> {
 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(metrics_); }
  ResponsivenessMetrics& Get() { return metrics_; }

 private:
  ResponsivenessMetrics metrics_;
};

// The events of one window, one after the other.
class Events {
 public:
  Events()
      : performance_(Performance::CreateForWorker(
            base::TimeTicks::Now(),
            /*cross_origin_isolated_capability=*/false)),
        metrics_(bindings::MakeGarbageCollected<HeldMetrics>()) {}

  void Dispatch(const TestEvent& event) {
    PerformanceEventTiming* const entry = MakeEntry(event);
    metrics_->Get().TryAssignInteractionId(*entry, *entry);
  }
  // The same while the last one is dispatched.
  void DispatchNested(const TestEvent& event) {
    const cppgc::Persistent<PerformanceEventTiming> outer = entries_.back();
    metrics_->Get().TryAssignInteractionId(*MakeEntry(event), *outer);
  }
  void Flush() { metrics_->Get().FlushAllEvents(); }
  uint64_t Count() const { return metrics_->Get().GetInteractionCount(); }

  // What each event got: the number of its interaction, from 1 up in the order
  // the interactions came, "-" for none or "?" if it is not known yet.
  std::string Interactions() const {
    std::vector<uint64_t> ids;
    std::string interactions;
    for (const cppgc::Persistent<PerformanceEventTiming>& entry : entries_) {
      if (!interactions.empty()) {
        interactions += " ";
      }
      if (!entry->HasInteractionId()) {
        interactions += "?";
        continue;
      }
      if (!entry->IsInteraction()) {
        interactions += "-";
        continue;
      }
      const auto it = std::ranges::find(ids, entry->InteractionId());
      interactions += base::NumberToString(it - ids.begin() + 1);
      if (it == ids.end()) {
        ids.push_back(entry->InteractionId());
      }
    }
    return interactions;
  }
  uint64_t IdOf(size_t index) const { return entries_[index]->InteractionId(); }

 private:
  PerformanceEventTiming* MakeEntry(const TestEvent& event) {
    PerformanceEventTiming::ReportingInfo info;
    info.creation_time = base::TimeTicks::Now();
    info.key_code = event.key_code;
    info.pointer_id = event.pointer_id;
    PerformanceEventTiming* const entry = PerformanceEventTiming::Create(
        std::u16string(event.type), info, /*cancelable=*/true, *performance_);
    entries_.emplace_back(entry);
    return entry;
  }

  // The isolate goes last, after everything on its heap.
  const TestIsolate isolate_;
  const cppgc::Persistent<Performance> performance_;
  const cppgc::Persistent<HeldMetrics> metrics_;
  std::vector<cppgc::Persistent<PerformanceEventTiming>> entries_;
};

std::string InteractionsOf(std::initializer_list<TestEvent> events) {
  Events dispatched;
  for (const TestEvent& event : events) {
    dispatched.Dispatch(event);
  }
  return dispatched.Interactions();
}

}  // namespace

// English typing: an input event is part of no interaction outside a
// composition, and a keypress of its keydown's, whose key code it lacks.
TEST(ResponsivenessMetrics, KeysOutsideComposition) {
  EXPECT_EQ(
      InteractionsOf({Key(u"keydown", 65), Key(u"keypress", 97),
                      Other(u"input"), Key(u"keyup", 65), Key(u"keydown", 8),
                      Other(u"input"), Key(u"keyup", 8)}),
      "1 1 - 1 2 - 2");
  // Two keys at once, of which the first comes up last.
  EXPECT_EQ(InteractionsOf({Key(u"keydown", 65), Key(u"keydown", 66),
                            Key(u"keyup", 66), Key(u"keyup", 65)}),
            "1 2 2 1");
  // A key held down has a keydown for each repeat.
  EXPECT_EQ(InteractionsOf({Key(u"keydown", 65), Key(u"keydown", 65),
                            Key(u"keyup", 65), Key(u"keyup", 65)}),
            "1 2 2 -");
}

// Japanese on macOS.
TEST(ResponsivenessMetrics, CompositionOfSingleKeydowns) {
  EXPECT_EQ(InteractionsOf({Key(u"keydown", 229), Other(u"compositionstart"),
                            Other(u"compositionupdate"), Other(u"input"),
                            Key(u"keyup", 65), Key(u"keydown", 229),
                            Other(u"compositionupdate"), Other(u"input"),
                            Other(u"compositionend"), Key(u"keyup", 66)}),
            "1 - - 1 1 2 - 2 - 2");
}

// Chinese on macOS, whose last input no key made.
TEST(ResponsivenessMetrics, CompositionToAFinalInput) {
  EXPECT_EQ(InteractionsOf({Key(u"keydown", 229), Other(u"compositionstart"),
                            Other(u"compositionupdate"), Other(u"input"),
                            Key(u"keyup", 65), Key(u"keydown", 229),
                            Other(u"compositionupdate"), Other(u"input"),
                            Key(u"keyup", 66), Other(u"compositionupdate"),
                            Other(u"input"), Other(u"compositionend")}),
            "1 - - 1 1 2 - 2 2 - 3 -");
}

// Chinese on Windows, where each key comes up twice.
TEST(ResponsivenessMetrics, CompositionOfSeveralKeyups) {
  EXPECT_EQ(InteractionsOf({Key(u"keydown", 229), Other(u"compositionstart"),
                            Other(u"compositionupdate"), Other(u"input"),
                            Key(u"keyup", 229), Key(u"keyup", 65),
                            Key(u"keydown", 229), Other(u"compositionupdate"),
                            Other(u"input"), Key(u"keyup", 229),
                            Key(u"keyup", 66), Other(u"compositionupdate"),
                            Other(u"input"), Other(u"compositionend")}),
            "1 - - 1 1 1 2 - 2 2 2 - 3 -");
}

// Smart suggestions on Android: the keydown after a composition ends is outside
// of it.
TEST(ResponsivenessMetrics, KeysAfterAComposition) {
  EXPECT_EQ(
      InteractionsOf({Key(u"keydown", 229), Other(u"compositionstart"),
                      Other(u"compositionupdate"), Other(u"input"),
                      Key(u"keyup", 229), Other(u"compositionupdate"),
                      Other(u"input"), Other(u"compositionend"),
                      Key(u"keydown", 68), Other(u"input"), Key(u"keyup", 68)}),
      "1 - - 1 1 - 2 - 3 - 3");
}

TEST(ResponsivenessMetrics, EventsOfAPointer) {
  EXPECT_EQ(InteractionsOf({Pointer(u"pointerdown", 1)}), "?");
  EXPECT_EQ(
      InteractionsOf({Pointer(u"pointerdown", 1), Pointer(u"pointerup", 1)}),
      "1 1");
  // The mouse's own events are none.
  EXPECT_EQ(InteractionsOf({Pointer(u"pointerdown", 1), Other(u"mousedown"),
                            Pointer(u"pointerup", 1), Other(u"mouseup"),
                            Pointer(u"click", 1), Pointer(u"pointerdown", 1),
                            Other(u"mousedown"), Pointer(u"pointerup", 1),
                            Other(u"mouseup"), Pointer(u"click", 1),
                            Other(u"dblclick")}),
            "1 - 1 - 1 2 - 2 - 2 -");
  // A pointerup alone is none, and so the click after it is one of its own.
  EXPECT_EQ(InteractionsOf({Pointer(u"pointerup", 1), Pointer(u"click", 1)}),
            "- 1");
  EXPECT_EQ(InteractionsOf({Pointer(u"pointerup", 1), Pointer(u"click", 0)}),
            "- 1");
  EXPECT_EQ(InteractionsOf({Pointer(u"click", 0)}), "1");
  EXPECT_EQ(InteractionsOf({Pointer(u"pointerdown", 1), Pointer(u"click", 1)}),
            "1 1");
  // Two pointers at once.
  EXPECT_EQ(
      InteractionsOf({Pointer(u"pointerdown", 1), Pointer(u"pointerdown", 2),
                      Pointer(u"pointerup", 2), Pointer(u"pointerup", 1)}),
      "1 2 2 1");
}

TEST(ResponsivenessMetrics, PointersThatDoNotClick) {
  // As a drag or a scroll begins.
  EXPECT_EQ(
      InteractionsOf({Pointer(u"pointerdown", 1), Pointer(u"pointercancel", 1),
                      Pointer(u"pointerup", 1)}),
      "- - -");
  // Another pointerdown means that the pointerup of the first went elsewhere.
  EXPECT_EQ(
      InteractionsOf({Pointer(u"pointerdown", 1), Pointer(u"pointerdown", 1),
                      Pointer(u"pointerup", 1)}),
      "- 1 1");
  // A contextmenu may keep the pointerup away. Itself, it is none.
  EXPECT_EQ(
      InteractionsOf({Pointer(u"pointerdown", 1), Pointer(u"contextmenu", 1)}),
      "1 -");
  EXPECT_EQ(
      InteractionsOf({Pointer(u"pointerdown", 1), Pointer(u"contextmenu", 1),
                      Pointer(u"pointerup", 1)}),
      "1 - 1");
}

// The click of a key, which has no pointer, belongs to the key.
TEST(ResponsivenessMetrics, ClicksOfKeys) {
  EXPECT_EQ(InteractionsOf({Key(u"keydown", 32), Key(u"keypress", 32),
                            Key(u"keyup", 32), Pointer(u"click", -1),
                            Pointer(u"click", -1)}),
            "1 1 1 1 2");
}

// The click of a label's control comes while the label's is dispatched.
TEST(ResponsivenessMetrics, NestedClicks) {
  Events events;
  events.Dispatch(Pointer(u"pointerdown", 1));
  events.Dispatch(Pointer(u"pointerup", 1));
  events.Dispatch(Pointer(u"click", 1));
  events.DispatchNested(Pointer(u"click", 1));
  EXPECT_EQ(events.Interactions(), "1 1 1 -");
}

TEST(ResponsivenessMetrics, IdsGoUpBySevenAndTheirCountByOne) {
  Events events;
  EXPECT_EQ(events.Count(), 0u);
  events.Dispatch(Key(u"keydown", 65));
  events.Dispatch(Pointer(u"pointerdown", 1));
  EXPECT_EQ(events.Count(), 1u);
  // Those that wait get theirs as the page is hidden, and the rest is
  // forgotten.
  events.Flush();
  EXPECT_EQ(events.Count(), 2u);
  events.Dispatch(Key(u"keyup", 65));
  events.Dispatch(Pointer(u"pointerup", 1));
  EXPECT_EQ(events.Interactions(), "1 2 - -");
  EXPECT_EQ(events.IdOf(1), events.IdOf(0) + 7);
  EXPECT_TRUE(events.IdOf(0) >= 107 && events.IdOf(0) <= 10007);
}

}  // namespace mitto
