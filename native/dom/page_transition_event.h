// Copyright (C) 2009 Apple Inc. All rights reserved.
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
//
// The HTML Standard's PageTransitionEvent, which a window fires as pageshow
// once its document has loaded, and as pagehide when a navigation unloads it.
// persisted says whether the document goes to or comes from the back/forward
// cache, which a Page never has.
//
// Upstream: third_party/blink/renderer/core/events/page_transition_event.h
// Upstream: third_party/blink/renderer/core/events/page_transition_event.cc

#ifndef MITTO_DOM_PAGE_TRANSITION_EVENT_H_
#define MITTO_DOM_PAGE_TRANSITION_EVENT_H_

#include <string>

#include "base/time/time.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"

namespace mitto {

class PageTransitionEvent final : public Event {
 public:
  static PageTransitionEvent* Create(
      const std::u16string& type,
      const bindings::PageTransitionEventInit& init);
  // A trusted event that bubbles and can be canceled, as Blink's
  // PageTransitionEvent(type, persisted) makes it for a window.
  static PageTransitionEvent* CreateTrusted(const std::u16string& type,
                                            bool persisted);
  // PageTransitionEvent::CreatePersistedPageshow(): the pageshow of a page
  // that the back/forward cache restores, whose timeStamp is
  // `navigation_start`, the start of the traversal that restored it.
  static PageTransitionEvent* CreatePersistedPageshow(
      base::TimeTicks navigation_start);

  PageTransitionEvent(const std::u16string& type,
                      const bindings::PageTransitionEventInit& init);
  ~PageTransitionEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  bool Persisted() const { return persisted_; }

 private:
  const bool persisted_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PAGE_TRANSITION_EVENT_H_
