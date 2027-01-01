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
// profile that has granted nothing, and denied nothing but what Local Network
// Access refused. The renderer reads the descriptor as Blink's
// ParsePermissionDescriptor() does, with its checks and messages; the state is
// the one that Chrome's browser gives each kind of permission then, on a secure
// page and elsewhere, and in a page's frames. The Session keeps what it refused
// of Local Network Access, so a query of those permissions waits for its
// answer, and the queries after it behind that one, as Chrome's browser answers
// a context's in order.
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

#include <stdint.h>

#include <set>
#include <string>
#include <string_view>

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/ip_address_space.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-promise.h"

namespace mitto {

class ExecutionContext;
class PermissionStatusListener;

class Permissions final : public bindings::ScriptWrappable {
 public:
  static Permissions* Create();

  Permissions();
  ~Permissions() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  v8::Local<v8::Promise> Query(v8::Local<v8::Object> permission,
                               bindings::ExceptionState& exception_state);

 private:
  // A query that waits for the Session's answer, or behind one that does.
  class PendingQuery;

  // GetOrCreatePermissionStatusListener(): the one of the kind of permission
  // that `kind` numbers, whose first descriptor was named `name`.
  PermissionStatusListener& ListenerOf(int kind, std::u16string_view name);
  // Asks the Session about Local Network Access for `context`, and returns the
  // question's number, or 0 for a context that has no Session.
  uint64_t AskSession(ExecutionContext& context);
  // What the Session tells `context` as it had the ID `asked_as`: the answer to
  // `question`, or a change for 0.
  void OnLocalNetworkPermissions(ExecutionContext& context,
                                 uint64_t asked_as,
                                 uint64_t question,
                                 network::LocalNetworkRefusals refusals);
  // A new PermissionStatus of `listener`, whose state is now `state`, unless
  // Local Network Access has refused it, and which hears each change from here
  // on that `listener` does, which starts to listen with the first one, as the
  // document that `context` has by then.
  v8::Local<v8::Value> NewStatus(v8::Isolate* isolate,
                                 ExecutionContext& context,
                                 PermissionStatusListener& listener,
                                 std::u16string_view state);
  void ContextDestroyed(ExecutionContext& context);

  // One for each kind of permission that was asked about, as Blink keeps them.
  HeapVector<PermissionStatusListener> listeners_;
  // In the order that they were made.
  HeapVector<PendingQuery> pending_;
  // What the Session last said of Local Network Access.
  network::LocalNetworkRefusals refusals_;
  // The IDs that the context had when it asked the Session: a window's initial
  // about:blank gives its window, and this with it, to the next document.
  std::set<uint64_t> asked_as_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERMISSIONS_H_
