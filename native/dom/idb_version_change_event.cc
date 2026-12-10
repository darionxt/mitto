// Copyright (C) 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/idb_version_change_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_idb_version_change_event.h"

namespace mitto {

// static
IDBVersionChangeEvent* IDBVersionChangeEvent::Create(
    const std::u16string& type,
    const bindings::IDBVersionChangeEventInit& init) {
  // The init dictionary's bubbles, cancelable and composed count for nothing.
  return bindings::MakeGarbageCollected<IDBVersionChangeEvent>(
      type, init.old_version, init.new_version, init.data_loss == u"total",
      std::u16string());
}

// static
IDBVersionChangeEvent* IDBVersionChangeEvent::CreateTrusted(
    const std::u16string& type,
    uint64_t old_version,
    std::optional<uint64_t> new_version,
    bool data_loss,
    const std::u16string& data_loss_message) {
  IDBVersionChangeEvent* const event =
      bindings::MakeGarbageCollected<IDBVersionChangeEvent>(
          type, old_version, new_version, data_loss, data_loss_message);
  event->SetTrusted(true);
  return event;
}

IDBVersionChangeEvent::IDBVersionChangeEvent(
    const std::u16string& type,
    uint64_t old_version,
    std::optional<uint64_t> new_version,
    bool data_loss,
    const std::u16string& data_loss_message)
    : Event(type, bindings::EventInit()),
      old_version_(old_version),
      new_version_(new_version),
      data_loss_(data_loss),
      data_loss_message_(data_loss_message) {}

IDBVersionChangeEvent::~IDBVersionChangeEvent() = default;

const bindings::WrapperTypeInfo* IDBVersionChangeEvent::GetWrapperTypeInfo()
    const {
  return &bindings::V8IDBVersionChangeEvent::kWrapperTypeInfo;
}

}  // namespace mitto
