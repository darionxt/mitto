// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/trustedtypes/trusted_type_policy.cc

#include "mitto/dom/trusted_type_policy.h"

#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_context.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_trusted_type_policy.h"
#include "mitto/dom/trusted_html.h"
#include "mitto/dom/trusted_script.h"
#include "mitto/dom/trusted_script_url.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

TrustedTypePolicy::Callback::Callback() = default;

TrustedTypePolicy::Callback::Callback(
    v8::Isolate* isolate,
    const std::optional<v8::Local<v8::Function>>& callback) {
  if (callback) {
    function.Reset(isolate, *callback);
    realms = CallbackRealms(isolate, *callback);
  }
}

TrustedTypePolicy::Callback::~Callback() = default;

TrustedTypePolicy::TrustedTypePolicy(
    v8::Isolate* isolate,
    std::u16string name,
    const bindings::TrustedTypePolicyOptions& options)
    : name_(std::move(name)),
      create_html_(isolate, options.create_html),
      create_script_(isolate, options.create_script),
      create_script_url_(isolate, options.create_script_url) {}

TrustedTypePolicy::~TrustedTypePolicy() = default;

const bindings::WrapperTypeInfo* TrustedTypePolicy::GetWrapperTypeInfo() const {
  return &bindings::V8TrustedTypePolicy::kWrapperTypeInfo;
}

void TrustedTypePolicy::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(create_html_.function);
  visitor->Trace(create_script_.function);
  visitor->Trace(create_script_url_.function);
  bindings::ScriptWrappable::Trace(visitor);
}

TrustedHTML* TrustedTypePolicy::CreateHTML(
    const std::u16string& input,
    const std::vector<v8::Local<v8::Value>>& args,
    bindings::ExceptionState& exception_state) {
  // https://w3c.github.io/trusted-types/dist/spec/#create-a-trusted-type-algorithm
  // with |type name| being TrustedHTML. Step 4: "If policyValue is null or
  // undefined, set dataString to the empty string."
  const std::optional<std::optional<std::u16string>> value =
      Invoke(create_html_, "createHTML", "CreateHTMLCallback", input, args,
             false, exception_state);
  if (!value) {
    return nullptr;
  }
  return bindings::MakeGarbageCollected<TrustedHTML>(value->value_or(u""));
}

TrustedScript* TrustedTypePolicy::CreateScript(
    const std::u16string& input,
    const std::vector<v8::Local<v8::Value>>& args,
    bindings::ExceptionState& exception_state) {
  const std::optional<std::optional<std::u16string>> value =
      Invoke(create_script_, "createScript", "CreateScriptCallback", input,
             args, false, exception_state);
  if (!value) {
    return nullptr;
  }
  return bindings::MakeGarbageCollected<TrustedScript>(value->value_or(u""));
}

TrustedScriptURL* TrustedTypePolicy::CreateScriptURL(
    const std::u16string& input,
    const std::vector<v8::Local<v8::Value>>& args,
    bindings::ExceptionState& exception_state) {
  // CreateURLCallback gives a USVString?.
  const std::optional<std::optional<std::u16string>> value =
      Invoke(create_script_url_, "createScriptURL", "CreateURLCallback", input,
             args, true, exception_state);
  if (!value) {
    return nullptr;
  }
  return bindings::MakeGarbageCollected<TrustedScriptURL>(value->value_or(u""));
}

std::optional<std::optional<std::u16string>> TrustedTypePolicy::Invoke(
    const Callback& callback,
    std::string_view member,
    std::string_view callback_name,
    const std::u16string& input,
    const std::vector<v8::Local<v8::Value>>& args,
    bool usv,
    bindings::ExceptionState& exception_state) const {
  // https://w3c.github.io/trusted-types/dist/spec/#get-trusted-type-policy-value-algorithm
  v8::Isolate* const isolate = exception_state.GetIsolate();
  if (callback.function.IsEmpty()) {
    exception_state.ThrowTypeError(
        base::StrCat({"Policy ", base::UTF16ToUTF8(name_),
                      "'s TrustedTypePolicyOptions did not specify a '", member,
                      "' member."}));
    return std::nullopt;
  }
  // Blink's TryRethrowScope: what the call throws goes to the caller.
  const bindings::TryRethrowScope rethrow(isolate, exception_state);
  const v8::Local<v8::Function> function = callback.function.Get(isolate);
  v8::Local<v8::Context> relevant;
  if (!function->GetCreationContext(isolate).ToLocal(&relevant)) {
    relevant = isolate->GetCurrentContext();
  }
  // The generated callback's IsCallbackFunctionRunnable() check.
  if (!callback.realms.IsRunnable()) {
    ExecutionContext::ThrowCallbackNotRunnable(isolate, relevant);
    return std::nullopt;
  }
  // CallbackInvokeHelper: the realm that gave the callback is the backup
  // incumbent, and the call runs in the callback's relevant realm, with the
  // input and the other arguments made there, and no `this`.
  std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
  if (ExecutionContext* const incumbent = callback.realms.incumbent();
      incumbent && incumbent->IsWindow()) {
    v8::Local<v8::Context> incumbent_context;
    if (static_cast<Window*>(incumbent)
            ->ContextOfGlobalProxy(isolate)
            .ToLocal(&incumbent_context)) {
      incumbent_scope.emplace(incumbent_context);
    }
  }
  const v8::Context::Scope relevant_scope(relevant);
  std::vector<v8::Local<v8::Value>> arguments;
  arguments.reserve(args.size() + 1);
  arguments.push_back(bindings::ToV8String(isolate, input));
  arguments.insert(arguments.end(), args.begin(), args.end());
  v8::Local<v8::Value> result;
  {
    // V8ScriptRunner::CallFunction(): microtasks run once it returns if
    // nothing that runs them encloses it.
    const v8::MicrotasksScope microtasks_scope(
        relevant, v8::MicrotasksScope::kRunMicrotasks);
    if (!function
             ->Call(relevant, v8::Undefined(isolate),
                    static_cast<int>(arguments.size()), arguments.data())
             .ToLocal(&result)) {
      return std::nullopt;
    }
  }
  // Web IDL: null and undefined convert to null, anything else to a string.
  if (result->IsNullOrUndefined()) {
    return std::optional<std::u16string>();
  }
  std::u16string string;
  v8::TryCatch conversion(isolate);
  const bool converted =
      usv ? bindings::FromV8USVString(isolate, result, &string)
          : bindings::FromV8String(isolate, result, &string);
  if (!converted) {
    // Blink's generated callback converts its result in the callback's own
    // context, which goes in front of what that throws.
    if (conversion.HasCaught() && conversion.Exception()->IsObject()) {
      bindings::ApplyContextToException(
          isolate, conversion.Exception().As<v8::Object>(),
          v8::ExceptionContext::kOperation, callback_name, "invoke");
    }
    conversion.ReThrow();
    return std::nullopt;
  }
  return std::optional<std::u16string>(std::move(string));
}

}  // namespace mitto
