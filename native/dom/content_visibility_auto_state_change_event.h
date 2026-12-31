// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Containment's ContentVisibilityAutoStateChangeEvent, which an element of
// `content-visibility: auto` fires once it begins to skip its contents, or no
// longer does.
//
// Upstream: third_party/blink/renderer/core/display_lock/content_visibility_auto_state_change_event.h
// Upstream: third_party/blink/renderer/core/display_lock/content_visibility_auto_state_change_event.cc

#ifndef MITTO_DOM_CONTENT_VISIBILITY_AUTO_STATE_CHANGE_EVENT_H_
#define MITTO_DOM_CONTENT_VISIBILITY_AUTO_STATE_CHANGE_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"

namespace mitto {

class ContentVisibilityAutoStateChangeEvent final : public Event {
 public:
  static ContentVisibilityAutoStateChangeEvent* Create(
      const std::u16string& type,
      const bindings::ContentVisibilityAutoStateChangeEventInit& init);
  // The trusted one that an element fires, which bubbles and can be canceled.
  static ContentVisibilityAutoStateChangeEvent* CreateTrusted(bool skipped);

  ContentVisibilityAutoStateChangeEvent(
      const std::u16string& type,
      const bindings::ContentVisibilityAutoStateChangeEventInit& init);
  ~ContentVisibilityAutoStateChangeEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The member of the interface.
  bool Skipped() const { return skipped_; }

 private:
  const bool skipped_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CONTENT_VISIBILITY_AUTO_STATE_CHANGE_EVENT_H_
