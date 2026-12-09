// Copyright (C) 2010 Google Inc. All rights reserved.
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

#include "mitto/bindings/script_wrappable.h"

#include <tuple>

#include "base/check.h"
#include "mitto/bindings/idl_member_installer.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-template.h"

namespace mitto::bindings {

void ScriptWrappable::Trace(cppgc::Visitor* visitor) const {
  v8::Object::Wrappable::Trace(visitor);
  visitor->Trace(wrapper_);
}

v8::Local<v8::Object> ScriptWrappable::ToV8(v8::Isolate* isolate) {
  if (!wrapper_.IsEmpty()) {
    return wrapper_.Get(isolate);
  }
  // An instance of the interface's template, made without calling its
  // constructor, as Blink makes the wrapper of an object that C++ created,
  // once the context has made the interface object, as Blink's
  // V8DOMWrapper::CreateWrapper() asks for it first, so that the prototype
  // has what the context decides. It is made in the relevant realm of the
  // receiver of the binding call that returns it, as Blink's bindings convert
  // a return value with the receiver's ScriptState, and otherwise in the
  // current context.
  const v8::Local<v8::Context> context =
      ReceiverRealmScope::CreationContext(isolate);
  const v8::Context::Scope context_scope(context);
  std::ignore = InterfaceObject(context, *GetWrapperTypeInfo());
  const v8::Local<v8::FunctionTemplate> interface_template =
      PerIsolateData::From(isolate)->InterfaceTemplate(isolate,
                                                       GetWrapperTypeInfo());
  const v8::Local<v8::Object> wrapper = interface_template->InstanceTemplate()
                                            ->NewInstance(context)
                                            .ToLocalChecked();
  AssociateWithWrapper(isolate, wrapper);
  return wrapper;
}

void ScriptWrappable::AssociateWithWrapper(v8::Isolate* isolate,
                                           v8::Local<v8::Object> wrapper) {
  CHECK(wrapper_.IsEmpty());
  v8::Object::Wrap(isolate, wrapper, this, GetWrapperTypeInfo()->tag);
  wrapper_.Reset(isolate, wrapper);
}

void ScriptWrappable::AssociateWithGlobalProxy(
    v8::Isolate* isolate,
    v8::Local<v8::Object> global_proxy) {
  CHECK(wrapper_.IsEmpty());
  v8::Object::WrapGlobal(isolate, global_proxy, this,
                         GetWrapperTypeInfo()->tag);
  wrapper_.Reset(isolate, global_proxy);
}

}  // namespace mitto::bindings
