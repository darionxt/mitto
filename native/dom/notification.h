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
// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Notifications API's Notification: what a page reads of it without showing
// one, its static maxActions, and permission and requestPermission() as Chrome
// answers them for a profile that has granted nothing, and its constructor,
// which runs Chrome's checks and fires error, since nobody has granted the
// permission. Its other members are Known Gaps.
//
// Upstream: third_party/blink/renderer/modules/notifications/notification.cc
// Upstream: third_party/blink/renderer/modules/notifications/notification_manager.cc
// Upstream: third_party/blink/renderer/modules/notifications/notification_data.cc
// Upstream: third_party/blink/public/common/notifications/notification_constants.h
// Upstream: components/permissions/permission_context_base.cc
// Upstream: chrome/browser/notifications/notification_permission_context.cc
// Upstream: components/content_settings/core/browser/content_settings_registry.cc

#ifndef MITTO_DOM_NOTIFICATION_H_
#define MITTO_DOM_NOTIFICATION_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/event_target.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

class Notification final : public EventTarget {
 public:
  static Notification* Create();
  // new Notification(title, options), as Blink's Notification::Create() and
  // CreateNotificationData() check `options`, with their messages, and
  // serialize its data for storage, which throws a DataCloneError for what
  // cannot be stored, such as a SharedArrayBuffer. The notification never
  // shows: SchedulePrepareShow() finds no permission, so error fires at it
  // from a task.
  static Notification* Create(const std::u16string& title,
                              const bindings::NotificationOptions& options,
                              bindings::ExceptionState& exception_state);
  // The one a Known Gap gives, whose wrapper is of `info`.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  Notification();
  ~Notification() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. kNotificationMaxActions.
  static uint32_t MaxActions() { return 2; }
  // "default" on a secure page, the state of a permission that nobody has
  // granted or denied, and "denied" elsewhere, as permissions.query() says for
  // "notifications".
  static std::u16string Permission();
  // On a secure page Chrome shows its prompt, which waits for a person, so the
  // promise never settles. Elsewhere the answer is "denied", from a task of
  // its own, which goes to the deprecated callback first.
  static v8::Local<v8::Promise> RequestPermission(
      std::optional<v8::Local<v8::Function>> deprecated_callback);

 private:
  // HasPendingActivity(): one that a page made is never closed, since it never
  // shows, so it stays until its context goes.
  CPPGC_PLUGIN_IGNORE("It is cleared once the context goes.")
  cppgc::Persistent<Notification> keep_alive_;
};

}  // namespace mitto

#endif  // MITTO_DOM_NOTIFICATION_H_
