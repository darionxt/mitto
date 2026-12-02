// Copyright (C) 2011 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/clipboard/data_transfer_item.cc

#include "mitto/dom/data_transfer_item.h"

#include <optional>
#include <tuple>
#include <utility>

#include "base/functional/bind.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_data_transfer_item.h"
#include "mitto/dom/data_object_item.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/file.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// RunGetAsStringTask(): the callback with the string, which a callback whose
// realm, or the realm of the script that gave it, has gone does not get, as
// InvokeAndReportException() checks; what it throws is reported.
void RunGetAsStringTask(v8::Isolate* isolate,
                        const v8::Global<v8::Function>& callback_handle,
                        const cppgc::Persistent<ExecutionContext>& incumbent,
                        const std::u16string& data) {
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Function> callback = callback_handle.Get(isolate);
  v8::Local<v8::Context> context;
  if (!callback->GetCreationContext(isolate).ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  if (!ExecutionContext::IsCallbackRunnable(isolate, context,
                                            incumbent.Get())) {
    return;
  }
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  const v8::TryCatch try_catch(isolate);
  {
    // CallbackInvokeHelper: the realm that gave the callback is the backup
    // incumbent of what it calls, as for a timer's function, until it
    // returns, before the microtasks that it queued run.
    std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
    if (incumbent && incumbent->IsWindow()) {
      v8::Local<v8::Context> incumbent_context;
      if (static_cast<Window*>(incumbent.Get())
              ->ContextOfGlobalProxy(isolate)
              .ToLocal(&incumbent_context)) {
        incumbent_scope.emplace(incumbent_context);
      }
    }
    v8::Local<v8::Value> arguments[] = {bindings::ToV8String(isolate, data)};
    std::ignore = callback->Call(context, v8::Undefined(isolate), 1, arguments);
  }
  if (try_catch.HasCaught() && try_catch.CanContinue()) {
    bindings::ReportExceptionInCallbackRealm(isolate, callback, try_catch);
  }
}

}  // namespace

DataTransferItem::DataTransferItem(DataTransfer* data_transfer,
                                   DataObjectItem* item)
    : data_transfer_(data_transfer), item_(item) {}

const bindings::WrapperTypeInfo* DataTransferItem::GetWrapperTypeInfo() const {
  return &bindings::V8DataTransferItem::kWrapperTypeInfo;
}

void DataTransferItem::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(data_transfer_);
  visitor->Trace(item_);
  bindings::ScriptWrappable::Trace(visitor);
}

std::u16string DataTransferItem::Kind() const {
  if (!data_transfer_->CanReadTypes()) {
    return std::u16string();
  }
  switch (item_->Kind()) {
    case DataObjectItem::kStringKind:
      return u"string";
    case DataObjectItem::kFileKind:
      return u"file";
  }
  NOTREACHED();
}

std::u16string DataTransferItem::Type() const {
  if (!data_transfer_->CanReadTypes()) {
    return std::u16string();
  }
  return item_->GetType();
}

void DataTransferItem::GetAsString(v8::Local<v8::Function> callback) {
  if (!data_transfer_->CanReadData()) {
    return;
  }
  if (callback.IsEmpty() || item_->Kind() != DataObjectItem::kStringKind) {
    return;
  }
  // [CallWith=ScriptState]: the task runner of the receiver's realm, whose
  // task runs nothing once its context has gone.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  PostTaskInContext(
      &ExecutionContext::OfReceiver(), TaskType::kUserInteraction,
      base::BindOnce(&RunGetAsStringTask, base::Unretained(isolate),
                     v8::Global<v8::Function>(isolate, callback),
                     cppgc::Persistent<ExecutionContext>(
                         ExecutionContext::Incumbent(isolate)),
                     item_->GetAsString()));
}

File* DataTransferItem::GetAsFile() const {
  if (!data_transfer_->CanReadData()) {
    return nullptr;
  }

  return item_->GetAsFile();
}

}  // namespace mitto
