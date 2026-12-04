#include "mitto/bindings/script_promise.h"

#include <tuple>

#include "base/check.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_function.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-primitive.h"

namespace mitto::bindings {

namespace {

ContextGoneCheck g_context_gone_check = nullptr;

}  // namespace

void SetContextGoneCheck(ContextGoneCheck check) {
  g_context_gone_check = check;
}

// Made in the relevant realm of the current call's receiver, as Blink makes a
// member's promises with the receiver's ScriptState, and otherwise in the
// current one (per_context_data.h).
ScriptPromiseResolver::ScriptPromiseResolver(v8::Isolate* isolate)
    : resolver_(isolate,
                v8::Promise::Resolver::New(
                    ReceiverRealmScope::CreationContext(isolate))
                    .ToLocalChecked()) {}

ScriptPromiseResolver::~ScriptPromiseResolver() = default;

v8::Local<v8::Promise> ScriptPromiseResolver::Promise(
    v8::Isolate* isolate) const {
  return resolver_.Get(isolate)->GetPromise();
}

void ScriptPromiseResolver::Resolve(v8::Isolate* isolate) {
  Resolve(isolate, v8::Undefined(isolate));
}

v8::Local<v8::Context> ScriptPromiseResolver::ContextToSettleIn(
    v8::Isolate* isolate) const {
  v8::Local<v8::Context> context;
  if (!resolver_.Get(isolate)->GetCreationContext(isolate).ToLocal(&context)) {
    return isolate->GetCurrentContext();
  }
  // ScriptPromiseResolverBase::PrepareToResolveOrReject(): no
  // ExecutionContext, no settling.
  if (g_context_gone_check && g_context_gone_check(isolate, context)) {
    return v8::Local<v8::Context>();
  }
  return context;
}

void ScriptPromiseResolver::Resolve(v8::Isolate* isolate,
                                    v8::Local<v8::Value> value) {
  if (settled_) {
    return;
  }
  const v8::Local<v8::Context> context = ContextToSettleIn(isolate);
  if (context.IsEmpty()) {
    return;
  }
  settled_ = true;
  const v8::Context::Scope context_scope(context);
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);
  std::ignore = resolver_.Get(isolate)->Resolve(context, value);
}

void ScriptPromiseResolver::Reject(v8::Isolate* isolate,
                                   v8::Local<v8::Value> reason) {
  if (settled_) {
    return;
  }
  const v8::Local<v8::Context> context = ContextToSettleIn(isolate);
  if (context.IsEmpty()) {
    return;
  }
  settled_ = true;
  const v8::Context::Scope context_scope(context);
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);
  std::ignore = resolver_.Get(isolate)->Reject(context, reason);
}

void ScriptPromiseResolver::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(resolver_);
}

v8::Local<v8::Promise> ResolvedUndefinedPromise(v8::Isolate* isolate) {
  return PromiseResolve(isolate, v8::Undefined(isolate));
}

v8::Local<v8::Promise> PromiseResolve(v8::Isolate* isolate,
                                      v8::Local<v8::Value> value) {
  CHECK(!value.IsEmpty());
  if (value->IsPromise()) {
    return value.As<v8::Promise>();
  }
  const v8::Local<v8::Context> context =
      ReceiverRealmScope::CreationContext(isolate);
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);
  const v8::Local<v8::Promise::Resolver> resolver =
      v8::Promise::Resolver::New(context).ToLocalChecked();
  std::ignore = resolver->Resolve(context, value);
  return resolver->GetPromise();
}

v8::Local<v8::Promise> RejectedPromise(v8::Isolate* isolate,
                                       v8::Local<v8::Value> reason) {
  CHECK(!reason.IsEmpty());
  const v8::Local<v8::Context> context =
      ReceiverRealmScope::CreationContext(isolate);
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);
  const v8::Local<v8::Promise::Resolver> resolver =
      v8::Promise::Resolver::New(context).ToLocalChecked();
  std::ignore = resolver->Reject(context, reason);
  return resolver->GetPromise();
}

v8::Local<v8::Promise> PromiseThen(v8::Isolate* isolate,
                                   v8::Local<v8::Promise> promise,
                                   ScriptFunction* on_fulfilled,
                                   ScriptFunction* on_rejected) {
  const v8::Local<v8::Context> context =
      ReceiverRealmScope::CreationContext(isolate);
  v8::Local<v8::Promise> result;
  if (on_fulfilled && on_rejected) {
    std::ignore =
        promise
            ->Then(context, on_fulfilled->ToV8Function(isolate),
                   on_rejected->ToV8Function(isolate))
            .ToLocal(&result);
  } else if (on_fulfilled) {
    std::ignore = promise->Then(context, on_fulfilled->ToV8Function(isolate))
                      .ToLocal(&result);
  } else if (on_rejected) {
    std::ignore = promise->Catch(context, on_rejected->ToV8Function(isolate))
                      .ToLocal(&result);
  } else {
    result = promise;
  }
  return result;
}

}  // namespace mitto::bindings
