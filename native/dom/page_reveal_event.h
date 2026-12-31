// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's PageRevealEvent: pagereveal, which a window's document
// gets at its first rendering opportunity, before the callbacks of that
// frame, as Blink's PageAnimator dispatches it. The Page's own has no view
// transition, as none goes from one document to another here.
//
// Upstream: third_party/blink/renderer/core/view_transition/page_reveal_event.cc
// Upstream: third_party/blink/renderer/core/view_transition/page_reveal_event.h

#ifndef MITTO_DOM_PAGE_REVEAL_EVENT_H_
#define MITTO_DOM_PAGE_REVEAL_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ViewTransition;

class PageRevealEvent final : public Event {
 public:
  static PageRevealEvent* Create(const std::u16string& type,
                                 const bindings::PageRevealEventInit& init);
  // A trusted pagereveal, which neither bubbles nor can be canceled.
  static PageRevealEvent* CreateTrusted();
  // One for a Known Gap that gives one.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  PageRevealEvent();
  PageRevealEvent(const std::u16string& type,
                  const bindings::PageRevealEventInit& init);
  ~PageRevealEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface.
  mitto::ViewTransition* ViewTransition() const;

 private:
  const cppgc::Member<mitto::ViewTransition> view_transition_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PAGE_REVEAL_EVENT_H_
