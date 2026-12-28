// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

// Event Timing's PerformanceEventTiming: how long an event of the user's took,
// from the input to what the display shows of it, as an entry of the type
// `event` or, for the first interaction, `first-input`.
//
// Upstream: third_party/blink/renderer/core/timing/performance_event_timing.cc
// Upstream: third_party/blink/renderer/core/timing/performance_event_timing.h

#ifndef MITTO_DOM_PERFORMANCE_EVENT_TIMING_H_
#define MITTO_DOM_PERFORMANCE_EVENT_TIMING_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/time/time.h"
#include "mitto/dom/performance_entry.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class EventTarget;
class Node;
class Performance;

class PerformanceEventTiming final : public PerformanceEntry {
 public:
  // The ID of an entry that is no interaction.
  static constexpr uint64_t kNoInteraction = 0;

  // Blink's EventTimingReportingInfo. The times are exact, and no page reads
  // them so.
  struct ReportingInfo {
    // The group of events that one frame ends.
    uint64_t frame_index = 0;
    base::TimeTicks creation_time;
    base::TimeTicks processing_start_time;
    base::TimeTicks processing_end_time;
    // When the display showed the frame after the event.
    base::TimeTicks presentation_time;
    // What ends the event instead, if anything does.
    base::TimeTicks fallback_time;
    // A KeyboardEvent's keyCode, and a PointerEvent's pointerId.
    std::optional<int32_t> key_code;
    std::optional<int32_t> pointer_id;
  };

  // An entry of the type `event` for an event of `performance`'s window.
  static PerformanceEventTiming* Create(std::u16string event_type,
                                        const ReportingInfo& reporting_info,
                                        bool cancelable,
                                        Performance& performance);
  // The one of the type `first-input` that says the same as `entry`.
  static PerformanceEventTiming* CreateFirstInputTiming(
      const PerformanceEventTiming& entry);

  PerformanceEventTiming(Kind kind,
                         std::u16string event_type,
                         const ReportingInfo& reporting_info,
                         bool cancelable,
                         Performance& performance);
  ~PerformanceEventTiming() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  double ProcessingStart() const;
  double ProcessingEnd() const;
  bool Cancelable() const { return cancelable_; }
  // The event's target while it is in the document that its window shows, and
  // in no shadow tree.
  Node* Target() const;
  uint64_t InteractionId() const;

  // PerformanceEntry:
  double Duration() const override;
  Kind GetKind() const override;
  std::u16string_view TypeName() const override;

  // What the queue of the entries uses.
  ReportingInfo& Info() { return reporting_info_; }
  const ReportingInfo& Info() const { return reporting_info_; }
  void SetTarget(EventTarget* target);
  void SetDuration(double duration) { rounded_duration_ = duration; }
  // kNoInteraction once it is known that the event is no interaction. A
  // pointerdown does not know until the pointer is up.
  void SetInteractionId(uint64_t id) { interaction_id_ = id; }
  bool HasInteractionId() const { return interaction_id_.has_value(); }
  bool IsInteraction() const {
    return interaction_id_.value_or(kNoInteraction) != kNoInteraction;
  }
  bool HasKnownEndTime() const;
  // Whether the display's next frame ends it, for an event that has been
  // dispatched.
  bool NeedsNextPaintMeasurement() const;
  bool IsReadyForReporting() const;
  base::TimeTicks GetEndTime() const;
  // The earliest fallback counts.
  void UpdateFallbackTime(base::TimeTicks fallback_time);

 protected:
  void BuildJSONValue(V8ObjectBuilder& builder) const override;

 private:
  const Kind kind_;
  const bool cancelable_;
  const cppgc::Member<Performance> performance_;
  ReportingInfo reporting_info_;
  double rounded_duration_ = 0;
  std::optional<uint64_t> interaction_id_;
  // An entry that waits holds no node.
  cppgc::WeakMember<Node> target_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERFORMANCE_EVENT_TIMING_H_
