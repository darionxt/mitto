// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/workers/worklet_module_tree_client.cc

#include "mitto/dom/worklet_module_tree_client.h"

#include <string>
#include <tuple>
#include <utility>

#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/dom_exception.h"
#include "mitto/dom/module_script.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/serialized_script_value.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/dom/worklet.h"
#include "mitto/dom/worklet_global_scope.h"
#include "mitto/dom/worklet_module_responses_map.h"
#include "mitto/url_user_info.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-message.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {
namespace {

// AugmentExceptionWithSourceLocation(): has the message of `exception` say
// where V8 found it, which its copy in the window's realm no longer knows.
void AugmentExceptionWithSourceLocation(v8::Isolate* isolate,
                                        v8::Local<v8::Value> exception) {
  if (!exception->IsObject()) {
    return;
  }
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::Local<v8::Object> object = exception.As<v8::Object>();
  const v8::Local<v8::String> message_key =
      v8::String::NewFromUtf8Literal(isolate, "message");
  v8::Local<v8::Value> message_value;
  if (!object->Get(context, message_key).ToLocal(&message_value) ||
      !message_value->IsString()) {
    return;
  }
  const v8::Local<v8::Message> message =
      v8::Exception::CreateMessage(isolate, exception);
  if (message.IsEmpty()) {
    return;
  }
  const v8::Local<v8::Value> resource_name = message->GetScriptResourceName();
  std::u16string location;
  if (!resource_name.IsEmpty() && resource_name->IsString()) {
    std::ignore = bindings::FromV8String(isolate, resource_name, &location);
  }
  if (location.empty()) {
    return;
  }
  std::u16string text;
  std::ignore = bindings::FromV8String(isolate, message_value, &text);
  base::StrAppend(&text, {u" (at ", location});
  if (const int line = message->GetLineNumber(context).FromMaybe(0)) {
    base::StrAppend(&text, {u":", base::NumberToString16(line)});
  }
  text += u")";
  std::ignore =
      object->Set(context, message_key, bindings::ToV8String(isolate, text));
}

// SerializedScriptValue::SerializeAndSwallowExceptions(): null for what
// cannot be copied.
std::optional<SerializedScriptValue> SerializeAndSwallowExceptions(
    v8::Isolate* isolate,
    v8::Local<v8::Value> value) {
  const v8::TryCatch try_catch(isolate);
  if (std::optional<SerializedScriptValue> serialized =
          SerializedScriptValue::Serialize(isolate, value)) {
    return serialized;
  }
  return SerializedScriptValue::Serialize(isolate, v8::Null(isolate));
}

// What the promise's AbortError says of a module at `url` that did not come,
// for `error` if it was the graph's root that failed.
std::u16string FailureMessage(const GURL& url,
                              const std::optional<WorkletModuleError>& error) {
  return base::UTF8ToUTF16(base::StrCat(
      {"Failed to load worklet module script: ",
       ElidedUrl(WithoutUserInfo(url)),
       !error ? std::string()
       : error->is_cross_origin
           ? " (a dependency or cross-origin script failed to load)"
           : WorkletModuleErrorSuffix(*error)}));
}

}  // namespace

WorkletModuleTreeClient::WorkletModuleTreeClient(
    WorkletGlobalScope& global_scope,
    const GURL& module_url,
    WorkletPendingTasks& pending_tasks)
    : global_scope_(&global_scope),
      module_url_(module_url),
      pending_tasks_(&pending_tasks) {}

WorkletModuleTreeClient::~WorkletModuleTreeClient() = default;

void WorkletModuleTreeClient::Trace(cppgc::Visitor* visitor) const {
  ModuleTreeClient::Trace(visitor);
  visitor->Trace(global_scope_);
  visitor->Trace(pending_tasks_);
}

void WorkletModuleTreeClient::NotifyModuleTreeLoadFinished(
    ModuleScript* module_script) {
  if (!global_scope_->HasContext()) {
    PostAbort(std::nullopt);
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  DCHECK_EQ(ExecutionContext::From(isolate, context), global_scope_.Get());
  // Step 3: "If script is null, then queue a task on outsideSettings's
  // responsible event loop to run these steps:"
  if (!module_script) {
    DOMException* const exception = DOMException::Create(
        FailureMessage(module_url_,
                       global_scope_->GetModuleResponsesMap()->GetEntryError(
                           module_url_, ModuleType::kJavaScriptOrWasm)),
        u"AbortError");
    const v8::Local<v8::Value> error = exception->ToV8(isolate);
    const v8::MicrotasksScope microtasks_scope(
        context, v8::MicrotasksScope::kDoNotRunMicrotasks);
    PostAbort(SerializeAndSwallowExceptions(isolate, error));
    return;
  }
  // Step 4: "If script's error to rethrow is not null, then queue a task on
  // outsideSettings's responsible event loop given script's error to rethrow
  // to run these steps:"
  if (module_script->HasErrorToRethrow()) {
    const v8::MicrotasksScope microtasks_scope(
        context, v8::MicrotasksScope::kDoNotRunMicrotasks);
    const v8::Local<v8::Value> error = module_script->CreateErrorToRethrow();
    AugmentExceptionWithSourceLocation(isolate, error);
    PostAbort(SerializeAndSwallowExceptions(isolate, error));
    return;
  }
  // Step 5: "Run a module script given script." What it throws is reported,
  // and the promise resolves all the same.
  {
    const v8::MicrotasksScope microtasks_scope(
        context, v8::MicrotasksScope::kRunMicrotasks);
    module_script->RunScript();
  }
  // Step 6: "Queue a task on outsideSettings's responsible event loop to run
  // these steps:"
  PostTaskInContext(
      &global_scope_->GetWindow(), TaskType::kInternalLoading,
      base::BindOnce(
          [](const cppgc::Persistent<WorkletPendingTasks>& tasks) {
            tasks->DecrementCounter();
          },
          cppgc::Persistent<WorkletPendingTasks>(pending_tasks_.Get())));
}

void WorkletModuleTreeClient::PostAbort(
    std::optional<SerializedScriptValue> error) {
  PostTaskInContext(
      &global_scope_->GetWindow(), TaskType::kInternalLoading,
      base::BindOnce(
          [](const cppgc::Persistent<WorkletPendingTasks>& tasks,
             const std::optional<SerializedScriptValue>& error) {
            tasks->Abort(error);
          },
          cppgc::Persistent<WorkletPendingTasks>(pending_tasks_.Get()),
          std::move(error)));
}

}  // namespace mitto
