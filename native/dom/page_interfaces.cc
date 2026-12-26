// Copyright (C) 2008, 2009, 2011 Google Inc. All rights reserved.
// Copyright (C) 2009, 2012 Google Inc. All rights reserved.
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
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/page_interfaces.h"

#include <utility>

#include "base/check.h"
#include "mitto/bindings/interface_objects.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_dedicated_worker_global_scope.h"
#include "mitto/bindings/v8_paint_worklet_global_scope.h"
#include "mitto/bindings/v8_window.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/dedicated_worker_global_scope.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_exception.h"
#include "mitto/dom/event_handlers.h"
#include "mitto/dom/html_tree_builder.h"
#include "mitto/dom/objects_behind.h"
#include "mitto/dom/paint_worklet_global_scope.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-template.h"

// Upstream: third_party/blink/renderer/bindings/core/v8/local_window_proxy.cc

namespace mitto {

v8::Local<v8::Context> NewPageContext(v8::Isolate* isolate,
                                      const ContextInit& init,
                                      std::u16string_view markup,
                                      DidCreateScriptContext did_create) {
  return NewPageContext(isolate, init, markup, v8::Local<v8::Object>(),
                        did_create);
}

v8::Local<v8::Context> NewPageContext(v8::Isolate* isolate,
                                      const ContextInit& init,
                                      std::u16string_view markup,
                                      v8::Local<v8::Object> global_proxy,
                                      DidCreateScriptContext did_create) {
  bindings::PerIsolateData* const data =
      bindings::PerIsolateData::From(isolate);
  data->SetDOMExceptionHooks(DOMException::BindingsHooks());
  bindings::PerIsolateData::ObjectHooks hooks = ObjectsBehindHooks();
  AddEventHandlerHooks(hooks);
  // A window's custom elements answer [HTMLConstructor].
  hooks.html_constructor = &custom_element::HTMLConstructor;
  data->SetObjectHooks(hooks);
  // A new document reports each Known Gap it reaches again.
  data->StartDocument();
  const v8::Local<v8::ObjectTemplate> global_template =
      data->InterfaceTemplate(isolate, &bindings::V8Window::kWrapperTypeInfo)
          ->InstanceTemplate();
  const v8::Local<v8::Context> context = v8::Context::New(
      isolate, nullptr, global_template,
      global_proxy.IsEmpty() ? v8::MaybeLocal<v8::Value>()
                             : v8::MaybeLocal<v8::Value>(global_proxy));
  const v8::Context::Scope context_scope(context);
  Window* const window = Window::Create();
  window->AssociateWithContext(isolate, context);
  window->SetTimeOrigin(init.time_origin);
  window->SetSecureContext(init.secure_context);
  bindings::SetSecureContext(context, init.secure_context);
  window->SetCrossOriginIsolatedCapability(init.cross_origin_isolated);
  bindings::SetCrossOriginIsolated(context, init.cross_origin_isolated);
  // LocalWindowProxy::Initialize(): the inspector and the embedder hear of the
  // context before its conditional features go in.
  did_create(context);
  bindings::InstallInterfaceObjects(context);
  // LocalWindowProxy::InstallConditionalFeatures(): then V8 extends the
  // context with what its embedder allows it, SharedArrayBuffer for a
  // cross-origin isolated window.
  isolate->InstallConditionalFeatures(context);
  // The document of about:blank is what the parser makes of no markup, as
  // the window's document, whose parser has the scripting flag.
  Document* const document = Document::CreateHTML();
  window->SetDocument(document);
  ParseHtmlDocument(*document, markup);
  return context;
}

// Upstream: third_party/blink/renderer/bindings/core/v8/worker_or_worklet_script_controller.cc
v8::Local<v8::Context> NewWorkerContext(v8::Isolate* isolate,
                                        const ContextInit& init,
                                        std::u16string name,
                                        DidCreateScriptContext did_create) {
  bindings::PerIsolateData* const data =
      bindings::PerIsolateData::From(isolate);
  CHECK(!data->is_window());
  data->SetDOMExceptionHooks(DOMException::BindingsHooks());
  bindings::PerIsolateData::ObjectHooks hooks = ObjectsBehindHooks();
  AddEventHandlerHooks(hooks);
  data->SetObjectHooks(hooks);
  data->StartDocument();
  const v8::Local<v8::ObjectTemplate> global_template =
      data->InterfaceTemplate(
              isolate,
              &bindings::V8DedicatedWorkerGlobalScope::kWrapperTypeInfo)
          ->InstanceTemplate();
  const v8::Local<v8::Context> context =
      v8::Context::New(isolate, nullptr, global_template);
  const v8::Context::Scope context_scope(context);
  DedicatedWorkerGlobalScope* const scope =
      DedicatedWorkerGlobalScope::Create(std::move(name));
  scope->AssociateWithContext(isolate, context);
  scope->SetTimeOrigin(init.time_origin);
  scope->SetSecureContext(init.secure_context);
  bindings::SetSecureContext(context, init.secure_context);
  scope->SetCrossOriginIsolatedCapability(init.cross_origin_isolated);
  bindings::SetCrossOriginIsolated(context, init.cross_origin_isolated);
  // Initialize() names the context to the debugger before
  // PrepareForEvaluation() makes the interface object of the global, which
  // installs what the context decides, and then has V8 extend the context.
  did_create(context);
  bindings::InstallWorkerInterfaceObjects(context);
  isolate->InstallConditionalFeatures(context);
  return context;
}

// Upstream: third_party/blink/renderer/modules/csspaint/paint_worklet_global_scope.cc
v8::Local<v8::Context> NewPaintWorkletContext(
    v8::Isolate* isolate,
    Window& window,
    WorkletModuleResponsesMap& module_responses_map,
    DidCreateScriptContext did_create) {
  // The window's context gave the isolate's data its hooks.
  const v8::Local<v8::ObjectTemplate> global_template =
      bindings::PerIsolateData::From(isolate)
          ->InterfaceTemplate(
              isolate, &bindings::V8PaintWorkletGlobalScope::kWrapperTypeInfo)
          ->InstanceTemplate();
  const v8::Local<v8::Context> context =
      v8::Context::New(isolate, nullptr, global_template);
  const v8::Context::Scope context_scope(context);
  bindings::SetWorklet(context);
  PaintWorkletGlobalScope* const scope =
      PaintWorkletGlobalScope::Create(window, module_responses_map);
  scope->AssociateWithContext(isolate, context);
  scope->BindToContext(isolate, context);
  // The window's, which the scope's own opaque origin has no part in.
  scope->SetSecureContext(window.IsSecureContext());
  bindings::SetSecureContext(context, window.IsSecureContext());
  scope->SetCrossOriginIsolatedCapability(
      window.CrossOriginIsolatedCapability());
  bindings::SetCrossOriginIsolated(context,
                                   window.CrossOriginIsolatedCapability());
  did_create(context);
  // What the console hears of them, it hears again of each scope.
  scope->InitContentSecurityPolicy(
      window.GetContentSecurityPolicy()->GetParsedPolicies());
  bindings::InstallPaintWorkletInterfaceObjects(context);
  isolate->InstallConditionalFeatures(context);
  return context;
}

}  // namespace mitto
