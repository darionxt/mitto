// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The events that document.createEvent() makes, as Blink's EventFactory and
// EventModulesFactory, which make_event_factory.py writes, make them.
//
// Upstream: third_party/blink/renderer/build/scripts/make_event_factory.py
// Upstream: third_party/blink/renderer/build/scripts/templates/event_factory.cc.tmpl
// Upstream: third_party/blink/renderer/core/events/event_interface_aliases.json5

#ifndef MITTO_DOM_EVENT_FACTORY_H_
#define MITTO_DOM_EVENT_FACTORY_H_

#include <string>

namespace mitto {

class Event;

// A new event of the interface that `name` names in any ASCII case, or one of
// its aliases names, such as "MouseEvents" for MouseEvent: with an empty type,
// neither bubbling nor cancelable, and not initialized until initEvent(), as
// each interface's Create() without arguments gives it. Null for a name that
// Blink's factories do not take, such as "ErrorEvent", which
// RemoveNonAllowlistedCreateEvent leaves out. TouchEvent's feature check is
// the caller's, as in Blink's Document::createEvent().
Event* CreateEventOfInterfaceName(const std::u16string& name);

}  // namespace mitto

#endif  // MITTO_DOM_EVENT_FACTORY_H_
