// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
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

#include "mitto/dom/clipboard_event.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_clipboard_event.h"
#include "mitto/dom/data_transfer.h"

namespace mitto {

// static
ClipboardEvent* ClipboardEvent::Create(
    const std::u16string& type,
    const bindings::ClipboardEventInit& init) {
  return bindings::MakeGarbageCollected<ClipboardEvent>(type, init,
                                                        init.clipboard_data);
}

// static
ClipboardEvent* ClipboardEvent::Create(const std::u16string& type,
                                       DataTransfer& clipboard_data) {
  bindings::EventInit init;
  init.bubbles = true;
  init.cancelable = true;
  init.composed = true;
  ClipboardEvent* const event = bindings::MakeGarbageCollected<ClipboardEvent>(
      type, init, &clipboard_data);
  event->SetTrusted(true);
  return event;
}

ClipboardEvent::ClipboardEvent(const std::u16string& type,
                               const bindings::EventInit& init,
                               DataTransfer* clipboard_data)
    : Event(type, init), clipboard_data_(clipboard_data) {}

ClipboardEvent::~ClipboardEvent() = default;

const bindings::WrapperTypeInfo* ClipboardEvent::GetWrapperTypeInfo() const {
  return &bindings::V8ClipboardEvent::kWrapperTypeInfo;
}

void ClipboardEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(clipboard_data_);
}

}  // namespace mitto
