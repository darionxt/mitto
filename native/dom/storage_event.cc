// Copyright (C) 2008, 2009 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/storage_event.h"

#include <utility>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_storage_event.h"
#include "mitto/dom/storage.h"

namespace mitto {

// static
StorageEvent* StorageEvent::Create(const std::u16string& type,
                                   const bindings::StorageEventInit& init) {
  return bindings::MakeGarbageCollected<StorageEvent>(type, init);
}

// static
StorageEvent* StorageEvent::CreateForChange(
    const std::optional<std::u16string>& key,
    const std::optional<std::u16string>& old_value,
    const std::optional<std::u16string>& new_value,
    const std::u16string& url,
    Storage* storage_area) {
  auto* const event = bindings::MakeGarbageCollected<StorageEvent>(
      u"storage", bindings::EventInit(), key, old_value, new_value, url,
      storage_area);
  event->SetTrusted(true);
  return event;
}

StorageEvent::StorageEvent(const std::u16string& type,
                           const bindings::StorageEventInit& init)
    : Event(type, init),
      key_(init.key),
      old_value_(init.old_value),
      new_value_(init.new_value),
      url_(init.url),
      storage_area_(init.storage_area) {}

StorageEvent::StorageEvent(const std::u16string& type,
                           const bindings::EventInit& init,
                           std::optional<std::u16string> key,
                           std::optional<std::u16string> old_value,
                           std::optional<std::u16string> new_value,
                           std::u16string url,
                           Storage* storage_area)
    : Event(type, init),
      key_(std::move(key)),
      old_value_(std::move(old_value)),
      new_value_(std::move(new_value)),
      url_(std::move(url)),
      storage_area_(storage_area) {}

StorageEvent::~StorageEvent() = default;

const bindings::WrapperTypeInfo* StorageEvent::GetWrapperTypeInfo() const {
  return &bindings::V8StorageEvent::kWrapperTypeInfo;
}

void StorageEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(storage_area_);
}

void StorageEvent::InitStorageEvent(
    const std::u16string& type,
    bool bubbles,
    bool cancelable,
    const std::optional<std::u16string>& key,
    const std::optional<std::u16string>& old_value,
    const std::optional<std::u16string>& new_value,
    const std::u16string& url,
    mitto::Storage* storage_area) {
  if (IsBeingDispatched()) {
    return;
  }
  InitEvent(type, bubbles, cancelable);
  key_ = key;
  old_value_ = old_value;
  new_value_ = new_value;
  url_ = url;
  storage_area_ = storage_area;
}

}  // namespace mitto
