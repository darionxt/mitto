// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006 Apple Computer, Inc.
// Copyright (C) 2013 Samsung Electronics.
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
// The HTML Standard's BeforeUnloadEvent, which a window fires before a
// navigation unloads its document, and whose cancellation or returnValue asks
// the user to stay, which Chrome does only for a page that the user has
// activated. A page can make one only with document.createEvent().
//
// Upstream: third_party/blink/renderer/core/events/before_unload_event.h

#ifndef MITTO_DOM_BEFORE_UNLOAD_EVENT_H_
#define MITTO_DOM_BEFORE_UNLOAD_EVENT_H_

#include <string>

#include "mitto/dom/event.h"

namespace mitto {

class BeforeUnloadEvent final : public Event {
 public:
  // A trusted beforeunload that can be canceled and does not bubble, as
  // Blink's frame loader makes it.
  static BeforeUnloadEvent* Create();

  BeforeUnloadEvent();
  // One that is not trusted, as document.createEvent() makes it.
  BeforeUnloadEvent(const std::u16string& type,
                    const bindings::EventInit& init);
  ~BeforeUnloadEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  bool IsBeforeUnloadEvent() const override;

  // The members of the interface.
  const std::u16string& ReturnValue() const { return return_value_; }
  void SetReturnValue(const std::u16string& value) { return_value_ = value; }

 private:
  std::u16string return_value_;
};

}  // namespace mitto

#endif  // MITTO_DOM_BEFORE_UNLOAD_EVENT_H_
