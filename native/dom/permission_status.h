// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Permissions' PermissionStatus: the state of a permission that
// navigator.permissions.query() gives, and its name as Blink writes it. Both
// are its PermissionStatusListener's, which those of the same kind share, and
// which has it fire its change event.
//
// Upstream: third_party/blink/renderer/modules/permissions/permission_status.h
// Upstream: third_party/blink/renderer/modules/permissions/permission_status.cc

#ifndef MITTO_DOM_PERMISSION_STATUS_H_
#define MITTO_DOM_PERMISSION_STATUS_H_

#include <string>

#include "mitto/dom/event_target.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class PermissionStatusListener;

class PermissionStatus final : public EventTarget {
 public:
  static PermissionStatus* Create(PermissionStatusListener& listener);

  explicit PermissionStatus(PermissionStatusListener& listener);
  ~PermissionStatus() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The state has changed: the change event, in the realm of the object.
  void OnPermissionStatusChange();

  // The members of the interface.
  std::u16string Name() const;
  std::u16string State() const;

 private:
  const cppgc::Member<PermissionStatusListener> listener_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PERMISSION_STATUS_H_
