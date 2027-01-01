// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

// Which events of the user's belong to one interaction, a click or a tap or the
// press of a key, for interactionId of a PerformanceEventTiming, and how many
// interactions a window has had, for performance.interactionCount.
//
// Blink also gives an ID to the navigations that the user starts in the
// browser's own interface. Their entries are behind NavigationEventTiming,
// which the stable set lacks, and interactionCount leaves them out.
//
// Upstream: third_party/blink/renderer/core/timing/responsiveness_metrics.cc
// Upstream: third_party/blink/renderer/core/timing/responsiveness_metrics.h
// Upstream: third_party/blink/renderer/core/timing/performance_timeline_entry_id_generator.cc
// Upstream: third_party/blink/renderer/core/timing/performance_timeline_entry_id_generator.h

#ifndef MITTO_DOM_RESPONSIVENESS_METRICS_H_
#define MITTO_DOM_RESPONSIVENESS_METRICS_H_

#include <stdint.h>

#include <optional>

#include "base/containers/flat_map.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/performance_event_timing.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ResponsivenessMetrics {
  CPPGC_DISALLOW_NEW();

 public:
  ResponsivenessMetrics();
  ResponsivenessMetrics(const ResponsivenessMetrics&) = delete;
  ResponsivenessMetrics& operator=(const ResponsivenessMetrics&) = delete;
  ~ResponsivenessMetrics();

  void Trace(cppgc::Visitor* visitor) const;

  // Says whether `new_entry`, whose event is about to be dispatched, is part of
  // an interaction, and of which. A pointerdown learns it from the pointerup,
  // contextmenu, click or pointercancel that comes after it. `topmost_entry` is
  // that of the outermost event which is being dispatched, `new_entry` itself
  // if there is no other.
  void TryAssignInteractionId(PerformanceEventTiming& new_entry,
                              const PerformanceEventTiming& topmost_entry);

  // Gives each pointerdown that waits an ID, and forgets the rest, as the page
  // is hidden.
  void FlushAllEvents();

  uint64_t GetInteractionCount() const { return interaction_count_; }

 private:
  // The state machine of an input method: active from compositionstart to
  // compositionend, whose last events are an input and a keyup.
  enum class CompositionState { kNone, kActive, kEndOnKeyup };

  void HandleKeyboardInteraction(PerformanceEventTiming& new_entry);
  void HandleCompositionInteraction(PerformanceEventTiming& new_entry);
  void HandlePointerInteraction(PerformanceEventTiming& new_entry,
                                const PerformanceEventTiming& topmost_entry);

  // PerformanceTimelineEntryIdGenerator::IncrementId().
  uint64_t NewInteractionId();
  uint64_t AssignNewKeyboardInteractionId(int32_t key_code);
  // Gives the pointerdown that waits for `pointer_id` a new ID, which the rest
  // of the pointer's events get too.
  uint64_t CommitPendingPointerdown(int32_t pointer_id);
  // The index of the pointerdown of `pointer_id` that waits, if any.
  std::optional<size_t> FindPendingPointerdown(int32_t pointer_id) const;

  // The last ID given, from a random start on.
  uint64_t last_interaction_id_;
  uint64_t interaction_count_ = 0;
  // Those that do not know yet, one for each pointer.
  HeapVector<PerformanceEventTiming> pending_pointerdown_entries_;
  base::flat_map<int32_t, uint64_t> pointer_to_interaction_id_;
  base::flat_map<int32_t, uint64_t> key_code_to_interaction_id_;
  // For a keypress, whose keyCode is a character's, and the click of a key.
  std::optional<uint64_t> last_keydown_interaction_id_;
  CompositionState composition_state_ = CompositionState::kNone;
};

}  // namespace mitto

#endif  // MITTO_DOM_RESPONSIVENESS_METRICS_H_
