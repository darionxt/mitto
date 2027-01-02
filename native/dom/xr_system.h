// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// WebXR's XRSystem, navigator.xr: which sessions a page could have. A Machine
// has no headset, so it has those alone that a page draws in its own canvas.
// Starting one is a Known Gap.
//
// Upstream: third_party/blink/renderer/modules/xr/xr_system.cc

#ifndef MITTO_DOM_XR_SYSTEM_H_
#define MITTO_DOM_XR_SYSTEM_H_

#include <string>

#include "mitto/bindings/exception_state.h"
#include "mitto/dom/event_target.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

class XRSystem final : public EventTarget {
 public:
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  XRSystem();
  ~XRSystem() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // `mode` is one of XRSessionMode. An immersive one asks the browser for a
  // headset, and so is answered from a task of its own.
  v8::Local<v8::Promise> IsSessionSupported(
      const std::u16string& mode,
      bindings::ExceptionState& exception_state);
};

}  // namespace mitto

#endif  // MITTO_DOM_XR_SYSTEM_H_
