// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Event Timing's EventCounts, performance.eventCounts: how many events of each
// type that it counts the window has dispatched. Its entries come in the order
// Blink's HashMap of them iterates, as Chrome 157 gives it.
//
// Upstream: third_party/blink/renderer/core/timing/event_counts.cc

#ifndef MITTO_DOM_EVENT_COUNTS_H_
#define MITTO_DOM_EVENT_COUNTS_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

class EventCounts final : public bindings::ScriptWrappable {
 public:
  static EventCounts* Create();

  EventCounts();
  ~EventCounts() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The maplike's entries: each type and its count.
  std::vector<std::pair<std::u16string, uint64_t>> MaplikeEntries() const;

  // Whether it counts the events of `type`, whose entries a page then sees.
  static bool IsSupportedEventType(std::u16string_view type);
  // One more event of `type` is dispatched, which counts if it is of those.
  void Add(std::u16string_view type);

 private:
  static constexpr size_t kEventTypeCount = 36;

  // In the order of MaplikeEntries().
  std::array<uint64_t, kEventTypeCount> counts_ = {};
};

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_COUNTS_H_
