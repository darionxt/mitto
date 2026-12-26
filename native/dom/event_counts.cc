// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/event_counts.h"

#include <algorithm>
#include <optional>

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/v8_event_counts.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// The types that EventCounts::EventCounts() counts, in the order in which
// Chrome 157's HashMap of them gives them (Mac Chrome 157.0.8103.51,
// 2026-11-13), which follows how WTF hashes the names.
constexpr auto kEventTypes = std::to_array<std::u16string_view>({
    u"pointerdown",
    u"touchend",
    u"input",
    u"keydown",
    u"mouseleave",
    u"mouseenter",
    u"drop",
    u"beforeinput",
    u"pointerenter",
    u"dragend",
    u"pointercancel",
    u"compositionupdate",
    u"mousedown",
    u"dragleave",
    u"dragover",
    u"mouseup",
    u"pointerover",
    u"lostpointercapture",
    u"mouseover",
    u"gotpointercapture",
    u"dblclick",
    u"keyup",
    u"keypress",
    u"pointerup",
    u"compositionstart",
    u"auxclick",
    u"dragstart",
    u"touchstart",
    u"compositionend",
    u"pointerout",
    u"dragenter",
    u"touchcancel",
    u"click",
    u"contextmenu",
    u"mouseout",
    u"pointerleave",
});

// Where `type` is among them, or none.
std::optional<size_t> IndexOf(std::u16string_view type) {
  const auto it = std::ranges::find(kEventTypes, type);
  if (it == kEventTypes.end()) {
    return std::nullopt;
  }
  return static_cast<size_t>(it - kEventTypes.begin());
}

}  // namespace

// static
EventCounts* EventCounts::Create() {
  return bindings::MakeGarbageCollected<EventCounts>();
}

EventCounts::EventCounts() = default;
EventCounts::~EventCounts() = default;

const bindings::WrapperTypeInfo* EventCounts::GetWrapperTypeInfo() const {
  return &bindings::V8EventCounts::kWrapperTypeInfo;
}

std::vector<std::pair<std::u16string, uint64_t>> EventCounts::MaplikeEntries()
    const {
  std::vector<std::pair<std::u16string, uint64_t>> entries;
  static_assert(kEventTypes.size() == kEventTypeCount);
  for (size_t i = 0; i < kEventTypeCount; ++i) {
    entries.emplace_back(kEventTypes[i], counts_[i]);
  }
  // Blink adds these two behind NavigationEventTiming, which the stable set
  // lacks. Where they go in the HashMap's order is not known: at the end.
  if (bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
          ->features()
          .IsEnabled(bindings::RuntimeFeature::kNavigationEventTiming)) {
    entries.emplace_back(u"navigate", 0);
    entries.emplace_back(u"popstate", 0);
  }
  return entries;
}

// static
bool EventCounts::IsSupportedEventType(std::u16string_view type) {
  return IndexOf(type).has_value();
}

void EventCounts::Add(std::u16string_view type) {
  if (const std::optional<size_t> index = IndexOf(type)) {
    ++counts_[*index];
  }
}

}  // namespace mitto
