// Copyright 2026 The mitto Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/timing/responsiveness_metrics.cc
// Upstream: third_party/blink/renderer/core/timing/performance_timeline_entry_id_generator.cc
// Upstream: third_party/blink/renderer/core/timing/performance_timeline_entry_id_generator.h

#include "mitto/dom/responsiveness_metrics.h"

#include <stddef.h>

#include <string_view>

#include "base/check.h"
#include "base/containers/fixed_flat_set.h"
#include "base/rand_util.h"

namespace mitto {
namespace {

// PerformanceTimelineEntryIdInfo's kMinId, kMaxIdForReset, kMaxId, which is
// Number.MAX_SAFE_INTEGER, and kIdIncrement.
constexpr int kMinId = 100;
constexpr int kMaxIdForReset = 10000;
constexpr uint64_t kMaxId = (uint64_t{1} << 53) - 1;
constexpr uint64_t kIdIncrement = 7;

// The pointerId of a click or a contextmenu that no pointer made, Blink's
// PointerEventFactory::kReservedNonPointerId.
constexpr int32_t kReservedNonPointerId = -1;

// ResetWebExposedId().
uint64_t RandomId() {
  return static_cast<uint64_t>(base::RandIntInclusive(kMinId, kMaxIdForReset));
}

bool IsEventTypeForInteractionId(std::u16string_view type) {
  static constexpr auto kTypes = base::MakeFixedFlatSet<std::u16string_view>({
      u"click",
      u"compositionend",
      u"compositionstart",
      u"compositionupdate",
      u"contextmenu",
      u"input",
      u"keydown",
      u"keypress",
      u"keyup",
      u"pointercancel",
      u"pointerdown",
      u"pointerup",
  });
  return kTypes.contains(type);
}

bool IsCompositionOrInput(std::u16string_view type) {
  return type == u"compositionstart" || type == u"compositionupdate" ||
         type == u"compositionend" || type == u"input";
}

}  // namespace

ResponsivenessMetrics::ResponsivenessMetrics()
    : last_interaction_id_(RandomId()) {}

ResponsivenessMetrics::~ResponsivenessMetrics() = default;

void ResponsivenessMetrics::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(pending_pointerdown_entries_);
}

void ResponsivenessMetrics::TryAssignInteractionId(
    PerformanceEventTiming& new_entry,
    const PerformanceEventTiming& topmost_entry) {
  CHECK(!new_entry.HasInteractionId());
  const std::u16string_view type = new_entry.Name();
  if (!IsEventTypeForInteractionId(type)) {
    new_entry.SetInteractionId(PerformanceEventTiming::kNoInteraction);
    return;
  }
  if (IsCompositionOrInput(type)) {
    HandleCompositionInteraction(new_entry);
    return;
  }
  if (new_entry.Info().key_code) {
    if (composition_state_ != CompositionState::kNone) {
      HandleCompositionInteraction(new_entry);
    } else {
      HandleKeyboardInteraction(new_entry);
    }
    return;
  }
  // Click events always use the pointer handler, even if the click results from
  // a keyboard interaction, for example.
  HandlePointerInteraction(new_entry, topmost_entry);
}

void ResponsivenessMetrics::HandleKeyboardInteraction(
    PerformanceEventTiming& new_entry) {
  const std::u16string_view type = new_entry.Name();
  const int32_t key_code = new_entry.Info().key_code.value();
  if (type == u"keydown") {
    new_entry.SetInteractionId(AssignNewKeyboardInteractionId(key_code));
    return;
  }

  // Of a key whose keydown went elsewhere, none.
  uint64_t interaction_id = PerformanceEventTiming::kNoInteraction;
  const auto it = key_code_to_interaction_id_.find(key_code);
  if (it != key_code_to_interaction_id_.end()) {
    interaction_id = it->second;
  }

  if (type == u"keyup") {
    new_entry.SetInteractionId(interaction_id);
    // Clear the keycode map, but not `last_keydown_interaction_id_`, because a
    // click event may follow with kReservedNonPointerId and the only way to
    // match is using the most recent keydown event.
    if (it != key_code_to_interaction_id_.end()) {
      key_code_to_interaction_id_.erase(it);
    }
    return;
  }

  CHECK(type == u"keypress");
  new_entry.SetInteractionId(
      last_keydown_interaction_id_.value_or(interaction_id));
}

void ResponsivenessMetrics::HandleCompositionInteraction(
    PerformanceEventTiming& new_entry) {
  const std::u16string_view type = new_entry.Name();

  // If we aren't already in composition mode, event must be compositionstart.
  if (composition_state_ == CompositionState::kNone &&
      type != u"compositionstart") {
    new_entry.SetInteractionId(PerformanceEventTiming::kNoInteraction);
    return;
  }

  if (type == u"compositionstart") {
    // One can come without a compositionend before it, as the input method
    // moves elsewhere.
    composition_state_ = CompositionState::kActive;
    new_entry.SetInteractionId(PerformanceEventTiming::kNoInteraction);
    return;
  }
  if (type == u"compositionupdate") {
    new_entry.SetInteractionId(PerformanceEventTiming::kNoInteraction);
    return;
  }
  if (type == u"compositionend") {
    composition_state_ = CompositionState::kEndOnKeyup;
    new_entry.SetInteractionId(PerformanceEventTiming::kNoInteraction);
    return;
  }

  // Immediately after compositionend we treat the next input & keyup as the
  // last composition related events-- otherwise we reset to non-composition
  // mode, and move to the keyboard handler.
  if (composition_state_ == CompositionState::kEndOnKeyup && type != u"input" &&
      type != u"keyup") {
    composition_state_ = CompositionState::kNone;
    HandleKeyboardInteraction(new_entry);
    return;
  }

  if (type == u"keydown") {
    new_entry.SetInteractionId(
        AssignNewKeyboardInteractionId(new_entry.Info().key_code.value()));
    return;
  }
  if (type == u"keypress") {
    new_entry.SetInteractionId(last_interaction_id_);
    return;
  }
  if (type == u"keyup") {
    // This should be equivalent to `last_keydown_interaction_id_` but input
    // events currently clear this value.
    new_entry.SetInteractionId(last_interaction_id_);
    if (composition_state_ == CompositionState::kEndOnKeyup) {
      composition_state_ = CompositionState::kNone;
    }
    last_keydown_interaction_id_ = std::nullopt;
    return;
  }

  CHECK(type == u"input");
  new_entry.SetInteractionId(last_keydown_interaction_id_
                                 ? *last_keydown_interaction_id_
                                 : NewInteractionId());
  last_keydown_interaction_id_ = std::nullopt;
}

void ResponsivenessMetrics::HandlePointerInteraction(
    PerformanceEventTiming& new_entry,
    const PerformanceEventTiming& topmost_entry) {
  const std::u16string_view type = new_entry.Name();
  const int32_t pointer_id = new_entry.Info().pointer_id.value();
  const std::optional<size_t> pending = FindPendingPointerdown(pointer_id);

  if (type == u"pointerdown") {
    CHECK(pointer_id != kReservedNonPointerId);
    if (pending) {
      // "Cancel" any pending pointerdown for this same pointer id.
      pending_pointerdown_entries_[*pending]->SetInteractionId(
          PerformanceEventTiming::kNoInteraction);
      pending_pointerdown_entries_.erase(*pending);
    }
    pending_pointerdown_entries_.push_back(&new_entry);
    pointer_to_interaction_id_.erase(pointer_id);
    return;
  }

  if (type == u"pointercancel") {
    if (pending) {
      pending_pointerdown_entries_[*pending]->SetInteractionId(
          PerformanceEventTiming::kNoInteraction);
      pending_pointerdown_entries_.erase(*pending);
    }
    pointer_to_interaction_id_.erase(pointer_id);
    new_entry.SetInteractionId(PerformanceEventTiming::kNoInteraction);
    return;
  }

  if (type == u"contextmenu") {
    if (pending) {
      CommitPendingPointerdown(pointer_id);
    }
    new_entry.SetInteractionId(PerformanceEventTiming::kNoInteraction);
    return;
  }

  // The ID that the pointer's events before this one have, if any.
  std::optional<uint64_t> interaction_id;
  if (const auto it = pointer_to_interaction_id_.find(pointer_id);
      it != pointer_to_interaction_id_.end()) {
    interaction_id = it->second;
  }

  if (type == u"pointerup") {
    if (pending) {
      interaction_id = CommitPendingPointerdown(pointer_id);
    }
    // Pointerup without Pointerdown gets 0 id.
    new_entry.SetInteractionId(
        interaction_id.value_or(PerformanceEventTiming::kNoInteraction));
    return;
  }

  CHECK(type == u"click");
  // Non-pointer click events (keyboard or accessibility devices).
  if (pointer_id == kReservedNonPointerId && last_keydown_interaction_id_) {
    new_entry.SetInteractionId(*last_keydown_interaction_id_);
    last_keydown_interaction_id_ = std::nullopt;
    return;
  }
  // Pointer click following pointer events.
  if (interaction_id) {
    new_entry.SetInteractionId(*interaction_id);
    pointer_to_interaction_id_.erase(pointer_id);
    return;
  }
  // Pointerdown -> Click without pointerup.
  if (pending) {
    new_entry.SetInteractionId(CommitPendingPointerdown(pointer_id));
    return;
  }
  // Click event is nested in another click event. This happens when clicking on
  // the label of a labeled form control, which forwards the event to the
  // control. This gets an id of 0. Note: the duration is also attributed to the
  // outermost event.
  if (topmost_entry.IsInteraction() && topmost_entry.Name() == u"click") {
    new_entry.SetInteractionId(PerformanceEventTiming::kNoInteraction);
    return;
  }
  // Click event all on its own. Still gets a new id.
  new_entry.SetInteractionId(NewInteractionId());
}

uint64_t ResponsivenessMetrics::NewInteractionId() {
  ++interaction_count_;
  last_interaction_id_ += kIdIncrement;
  if (last_interaction_id_ > kMaxId) {
    last_interaction_id_ = RandomId();
  }
  return last_interaction_id_;
}

uint64_t ResponsivenessMetrics::AssignNewKeyboardInteractionId(
    int32_t key_code) {
  const uint64_t id = NewInteractionId();
  key_code_to_interaction_id_.insert_or_assign(key_code, id);
  last_keydown_interaction_id_ = id;
  return id;
}

uint64_t ResponsivenessMetrics::CommitPendingPointerdown(int32_t pointer_id) {
  const std::optional<size_t> pending = FindPendingPointerdown(pointer_id);
  CHECK(pending);
  const uint64_t id = NewInteractionId();
  pending_pointerdown_entries_[*pending]->SetInteractionId(id);
  pending_pointerdown_entries_.erase(*pending);
  pointer_to_interaction_id_.insert_or_assign(pointer_id, id);
  return id;
}

std::optional<size_t> ResponsivenessMetrics::FindPendingPointerdown(
    int32_t pointer_id) const {
  for (size_t i = 0; i < pending_pointerdown_entries_.size(); ++i) {
    if (pending_pointerdown_entries_[i]->Info().pointer_id == pointer_id) {
      return i;
    }
  }
  return std::nullopt;
}

void ResponsivenessMetrics::FlushAllEvents() {
  while (!pending_pointerdown_entries_.empty()) {
    CommitPendingPointerdown(
        pending_pointerdown_entries_[0]->Info().pointer_id.value());
  }
  composition_state_ = CompositionState::kNone;
  key_code_to_interaction_id_.clear();
  pointer_to_interaction_id_.clear();
  last_keydown_interaction_id_ = std::nullopt;
}

}  // namespace mitto
