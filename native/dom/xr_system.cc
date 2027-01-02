// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/xr_system.h"

#include <tuple>

#include "mitto/bindings/known_gap.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_xr_system.h"
#include "mitto/dom/document.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

// static
bindings::ScriptWrappable* XRSystem::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<XRSystem>(
      info, bindings::V8XRSystem::kWrapperTypeInfo);
}

XRSystem::XRSystem() = default;
XRSystem::~XRSystem() = default;

const bindings::WrapperTypeInfo* XRSystem::GetWrapperTypeInfo() const {
  return &bindings::V8XRSystem::kWrapperTypeInfo;
}

v8::Local<v8::Promise> XRSystem::IsSessionSupported(
    const std::u16string& mode,
    bindings::ExceptionState& exception_state) {
  Window& window = Window::OfReceiver();
  if (!window.HasContext()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "The navigator.xr object is no longer associated with a document.");
    return v8::Local<v8::Promise>();
  }
  // XRSystem::DisableBackForwardCache() registers kWebXR, sticky.
  window.DidUseBackForwardCacheBlocker();
  const bool is_inline = mode == u"inline";
  if (!is_inline && !window.GetDocument().IsFeatureEnabledOrReport(
                        "xr-spatial-tracking", /*message=*/"")) {
    exception_state.ThrowDOMException(
        "SecurityError",
        "Access to the feature \"xr\" is disallowed by permissions policy.");
    return v8::Local<v8::Promise>();
  }

  v8::Isolate* const isolate = exception_state.GetIsolate();
  const v8::Local<v8::Context> context =
      bindings::ReceiverRealmScope::CreationContext(isolate);
  const v8::Context::Scope receiver_scope(context);
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(context).ToLocal(&resolver)) {
    return v8::Local<v8::Promise>();
  }
  if (is_inline) {
    std::ignore = resolver->Resolve(context, v8::True(isolate));
  } else {
    ResolveFromTask(isolate, resolver, v8::False(isolate));
  }
  return resolver->GetPromise();
}

}  // namespace mitto
