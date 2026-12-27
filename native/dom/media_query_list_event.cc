// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/media_query_list_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_media_query_list_event.h"
#include "mitto/dom/media_query_list.h"

namespace mitto {

// static
MediaQueryListEvent* MediaQueryListEvent::Create(
    const std::u16string& type,
    const bindings::MediaQueryListEventInit& init) {
  return bindings::MakeGarbageCollected<MediaQueryListEvent>(type, init);
}

MediaQueryListEvent::MediaQueryListEvent(
    const std::u16string& type,
    const bindings::MediaQueryListEventInit& init)
    : Event(type, init), media_(init.media), matches_(init.matches) {}

MediaQueryListEvent::MediaQueryListEvent(MediaQueryList& list)
    : Event(u"change", bindings::EventInit()), list_(&list) {
  SetTrusted(true);
}

MediaQueryListEvent::~MediaQueryListEvent() = default;

const bindings::WrapperTypeInfo* MediaQueryListEvent::GetWrapperTypeInfo()
    const {
  return &bindings::V8MediaQueryListEvent::kWrapperTypeInfo;
}

void MediaQueryListEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(list_);
}

std::u16string MediaQueryListEvent::Media() const {
  return list_ ? list_->Media() : media_;
}

bool MediaQueryListEvent::Matches() const {
  return list_ ? list_->Matches() : matches_;
}

}  // namespace mitto
