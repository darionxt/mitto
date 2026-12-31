// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's PageSwapEvent, which only scripts make here: a document
// that a navigation is about to replace gets no pageswap yet.
//
// Upstream: third_party/blink/renderer/core/view_transition/page_swap_event.cc
// Upstream: third_party/blink/renderer/core/view_transition/page_swap_event.h

#ifndef MITTO_DOM_PAGE_SWAP_EVENT_H_
#define MITTO_DOM_PAGE_SWAP_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class NavigationActivation;
class ViewTransition;

class PageSwapEvent final : public Event {
 public:
  static PageSwapEvent* Create(const std::u16string& type,
                               const bindings::PageSwapEventInit& init);

  PageSwapEvent(const std::u16string& type,
                const bindings::PageSwapEventInit& init);
  ~PageSwapEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  NavigationActivation* Activation() const;
  mitto::ViewTransition* ViewTransition() const;

 private:
  const cppgc::Member<NavigationActivation> activation_;
  const cppgc::Member<mitto::ViewTransition> view_transition_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PAGE_SWAP_EVENT_H_
