// Copyright (C) 2010 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/hash_change_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_hash_change_event.h"

namespace mitto {

// static
HashChangeEvent* HashChangeEvent::Create(
    const std::u16string& type,
    const bindings::HashChangeEventInit& init) {
  return bindings::MakeGarbageCollected<HashChangeEvent>(type, init);
}

// static
HashChangeEvent* HashChangeEvent::CreateTrusted(const std::u16string& old_url,
                                                const std::u16string& new_url) {
  bindings::HashChangeEventInit init;
  init.old_url = old_url;
  init.new_url = new_url;
  HashChangeEvent* const event = Create(u"hashchange", init);
  event->SetTrusted(true);
  return event;
}

HashChangeEvent::HashChangeEvent(const std::u16string& type,
                                 const bindings::HashChangeEventInit& init)
    : Event(type, init),
      old_url_(init.old_url.value_or(std::u16string())),
      new_url_(init.new_url.value_or(std::u16string())) {}

HashChangeEvent::~HashChangeEvent() = default;

const bindings::WrapperTypeInfo* HashChangeEvent::GetWrapperTypeInfo() const {
  return &bindings::V8HashChangeEvent::kWrapperTypeInfo;
}

}  // namespace mitto
