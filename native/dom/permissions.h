// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Permissions, navigator.permissions: query() as Chrome answers it for a
// profile that has granted and denied nothing. The renderer reads the
// descriptor as Blink's ParsePermissionDescriptor() does, with its checks and
// messages; the state is the one that Chrome's browser gives each kind of
// permission then, on a secure page and elsewhere, and in a page's frames.
//
// Upstream: third_party/blink/renderer/modules/permissions/permissions.cc
// Upstream: third_party/blink/renderer/modules/permissions/permission_utils.cc
// Upstream: third_party/blink/renderer/modules/permissions/permission_descriptor.idl
// Upstream: third_party/blink/renderer/modules/permissions/permission_status_listener.cc
// Upstream: third_party/blink/common/permissions/permission_utils.cc
// Upstream: components/permissions/permission_context_base.cc
// Upstream: components/permissions/permission_manager.cc
// Upstream: components/permissions/permission_util.cc
// Upstream: content/browser/permissions/permission_controller_impl.cc
// Upstream: components/content_settings/core/browser/content_settings_registry.cc
// Upstream: components/permissions/contexts/clipboard_sanitized_write_permission_context.cc
// Upstream: components/permissions/contexts/keyboard_lock_permission_context.cc
// Upstream: components/permissions/contexts/pointer_lock_permission_context.cc
// Upstream: components/permissions/contexts/wake_lock_permission_context.cc
// Upstream: chrome/browser/background_fetch/background_fetch_permission_context.cc
// Upstream: chrome/browser/background_sync/periodic_background_sync_permission_context.cc
// Upstream: chrome/browser/notifications/notification_permission_context.cc
// Upstream: chrome/browser/storage_access_api/storage_access_grant_permission_context.cc
// Upstream: chrome/browser/top_level_storage_access_api/top_level_storage_access_permission_context.cc

#ifndef MITTO_DOM_PERMISSIONS_H_
#define MITTO_DOM_PERMISSIONS_H_

#include <map>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/permission_status.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-promise.h"

namespace mitto {

class Permissions final : public bindings::ScriptWrappable {
 public:
  static Permissions* Create();

  Permissions();
  ~Permissions() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  v8::Local<v8::Promise> Query(v8::Local<v8::Object> permission,
                               bindings::ExceptionState& exception_state);

 private:
  // What each kind of permission gives its PermissionStatus, as Blink keeps
  // one listener for each kind: the name of the first descriptor that the
  // document asked about, and the state of the latest answer.
  struct Listener {
    std::u16string name;
    scoped_refptr<PermissionStatus::SharedState> state;
  };
  std::map<int, Listener> listeners_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERMISSIONS_H_
