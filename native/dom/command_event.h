// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's CommandEvent, which a button whose command and
// commandfor name a target fires at it, with the command. Its source is the
// element that caused it, as the current target's tree sees it, which a
// shadow tree hides behind its host, as Blink's source() retargets it.
//
// Upstream: third_party/blink/renderer/core/events/command_event.h
// Upstream: third_party/blink/renderer/core/events/command_event.cc

#ifndef MITTO_DOM_COMMAND_EVENT_H_
#define MITTO_DOM_COMMAND_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Element;

class CommandEvent final : public Event {
 public:
  static CommandEvent* Create(const std::u16string& type,
                              const bindings::CommandEventInit& init);

  CommandEvent(const std::u16string& type,
               const bindings::CommandEventInit& init);
  ~CommandEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::u16string& Command() const { return command_; }
  Element* Source() const;

  // Event's: the source shapes the path with reference targets, which no
  // page sees.
  EventTarget* ReferenceSource() const override;

 private:
  const cppgc::Member<Element> source_;
  const std::u16string command_;
};

}  // namespace mitto

#endif  // MITTO_DOM_COMMAND_EVENT_H_
