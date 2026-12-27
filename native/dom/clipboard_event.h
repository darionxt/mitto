// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
//
// The Clipboard API's ClipboardEvent, which a copy, a cut or a paste fires with
// what it writes or reads.
//
// Upstream: third_party/blink/renderer/core/events/clipboard_event.h
// Upstream: third_party/blink/renderer/core/events/clipboard_event.cc

#ifndef MITTO_DOM_CLIPBOARD_EVENT_H_
#define MITTO_DOM_CLIPBOARD_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DataTransfer;

class ClipboardEvent final : public Event {
 public:
  static ClipboardEvent* Create(const std::u16string& type,
                                const bindings::ClipboardEventInit& init);
  // The trusted one of a command.
  static ClipboardEvent* Create(const std::u16string& type,
                                DataTransfer& clipboard_data);

  ClipboardEvent(const std::u16string& type,
                 const bindings::EventInit& init,
                 DataTransfer* clipboard_data);
  ~ClipboardEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  DataTransfer* ClipboardData() const { return clipboard_data_.Get(); }

 private:
  const cppgc::Member<DataTransfer> clipboard_data_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CLIPBOARD_EVENT_H_
