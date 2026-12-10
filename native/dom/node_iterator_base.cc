// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2000 Frederik Holljen (frederik.holljen@hig.no)
// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2008 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/node_iterator_base.h"

#include <optional>
#include <tuple>

#include "base/auto_reset.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/node.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

namespace mitto {

NodeIteratorBase::NodeIteratorBase(v8::Isolate* isolate,
                                   Node* root,
                                   uint32_t what_to_show,
                                   v8::Local<v8::Object> filter)
    : root_(root), what_to_show_(what_to_show) {
  if (!filter.IsEmpty()) {
    filter_.Reset(isolate, filter);
    incumbent_ = ExecutionContext::Incumbent(isolate);
    v8::Local<v8::Context> creation_context;
    if (filter->GetCreationContext(isolate).ToLocal(&creation_context)) {
      relevant_ = ExecutionContext::From(isolate, creation_context);
      relevant_context_.Reset(isolate, creation_context);
    }
    // CallbackInterfaceBase: a function is of its own realm; another object
    // has its creation context only if the incumbent realm may reach it
    // (BindingSecurity::ShouldAllowAccessToV8Context()).
    if (filter->IsCallable()) {
      has_relevant_realm_ = true;
    } else if (relevant_) {
      ExecutionContext* const incumbent = incumbent_.Get();
      has_relevant_realm_ =
          !incumbent || incumbent == relevant_.Get() ||
          !incumbent->IsWindow() || !relevant_->IsWindow() ||
          Window::CanAccess(*static_cast<Window*>(incumbent),
                            *static_cast<Window*>(relevant_.Get()));
    }
  }
}

NodeIteratorBase::~NodeIteratorBase() = default;

void NodeIteratorBase::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(root_);
  visitor->Trace(filter_);
  visitor->Trace(incumbent_);
  visitor->Trace(relevant_);
  visitor->Trace(relevant_context_);
}

v8::Local<v8::Object> NodeIteratorBase::Filter() const {
  return filter_.Get(v8::Isolate::GetCurrent());
}

std::optional<uint16_t> NodeIteratorBase::AcceptNode(
    Node* node,
    bindings::ExceptionState& exception_state) {
  if (active_) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "Filter function can't be recursive");
    return std::nullopt;
  }
  // The node types count from 1, and whatToShow's bits from 0.
  if (!((1u << (node->GetNodeType() - 1)) & what_to_show_)) {
    return kFilterSkip;
  }
  if (filter_.IsEmpty()) {
    return kFilterAccept;
  }
  const base::AutoReset<bool> active(&active_, true);
  v8::Isolate* const isolate = exception_state.GetIsolate();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  const v8::Local<v8::Object> filter = filter_.Get(isolate);
  v8::Local<v8::Context> incumbent;
  std::ignore = ExecutionContext::V8ContextOf(isolate, incumbent_.Get())
                    .ToLocal(&incumbent);
  // Blink's generated NodeFilter: CallbackRelevantScriptStateOrThrowException()
  // throws a SecurityError in the incumbent realm for a filter of no relevant
  // realm, and IsCallbackFunctionRunnable() an Error in its relevant realm for
  // one whose context, or the incumbent's, has gone.
  if (!has_relevant_realm_) {
    const v8::Context::Scope incumbent_scope(incumbent.IsEmpty() ? context
                                                                 : incumbent);
    bindings::ExceptionState security(isolate);
    security.ThrowDOMException(
        "SecurityError",
        "Failed to execute 'acceptNode' on 'NodeFilter': An invocation of the "
        "provided callback failed due to cross origin access.");
    return std::nullopt;
  }
  const v8::Local<v8::Context> relevant =
      relevant_context_.IsEmpty() ? context : relevant_context_.Get(isolate);
  if ((relevant_ && !relevant_->HasContext()) ||
      !ExecutionContext::IsCallbackRunnable(isolate, relevant,
                                            incumbent_.Get())) {
    ExecutionContext::ThrowCallbackNotRunnable(isolate, relevant);
    return std::nullopt;
  }
  // CallbackInvokeHelper: the call runs in the relevant realm, so that what
  // its lookup throws is of that realm, with the incumbent realm backed up,
  // around the microtasks that it runs once it returns.
  const v8::Context::Scope relevant_scope(relevant);
  std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
  if (!incumbent.IsEmpty()) {
    incumbent_scope.emplace(incumbent);
  }
  // Web IDL's "call a user object's operation": the filter itself if it can
  // be called, with no `this`, and otherwise its acceptNode, with the filter
  // for `this`.
  v8::Local<v8::Function> function;
  v8::Local<v8::Value> receiver = v8::Undefined(isolate);
  if (filter->IsFunction()) {
    function = filter.As<v8::Function>();
  } else {
    v8::Local<v8::Value> accept_node;
    {
      // CallbackInvokeHelper::PrepareForCall(): the lookup has a scope of its
      // own, which runs microtasks before the call if nothing encloses it.
      const v8::MicrotasksScope microtasks_scope(
          relevant, v8::MicrotasksScope::kRunMicrotasks);
      if (!filter
               ->Get(relevant,
                     v8::String::NewFromUtf8Literal(isolate, "acceptNode"))
               .ToLocal(&accept_node)) {
        return std::nullopt;
      }
      // Thrown in the scope, which then runs nothing.
      if (!accept_node->IsFunction()) {
        bindings::ThrowTypeError(isolate,
                                 "Failed to execute 'acceptNode' on "
                                 "'NodeFilter': The provided callback is not "
                                 "callable.");
        return std::nullopt;
      }
    }
    function = accept_node.As<v8::Function>();
    receiver = filter;
  }
  // [NodeWrapInOwnContext] on the argument: the node in the realm of its own
  // document.
  v8::Local<v8::Value> arguments[1];
  {
    v8::Local<v8::Context> node_context;
    if (!NodeWrapContext(isolate, *node, relevant).ToLocal(&node_context)) {
      node_context = relevant;
    }
    const bindings::ReceiverRealmScope node_realm(isolate, node_context);
    arguments[0] = bindings::ToV8(isolate, node);
  }
  v8::Local<v8::Value> result;
  {
    // V8ScriptRunner::CallFunction(): the call runs microtasks once it
    // returns if nothing that runs them encloses it, as when a body stream's
    // read resolves a promise from a networking task and V8 calls a `then`
    // getter, where Chrome runs them in the middle of the getter.
    const v8::MicrotasksScope microtasks_scope(
        relevant, v8::MicrotasksScope::kRunMicrotasks);
    if (!function->Call(relevant, receiver, 1, arguments).ToLocal(&result)) {
      return std::nullopt;
    }
  }
  uint16_t value;
  if (!bindings::FromV8Integer(isolate, result, &value)) {
    return std::nullopt;
  }
  return value;
}

}  // namespace mitto
