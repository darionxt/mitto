// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2000-2001 Dawit Alemayehu <adawit@kde.org>
// Copyright (C) 2006 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2010 Patrick Gansterer <paroga@paroga.com>
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU Lesser General Public License (LGPL)
// version 2 as published by the Free Software Foundation.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU Library General Public
// License along with this program; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301,
// USA.
//
// This code is based on the java implementation in HTTPClient
// package by Ronald Tschalaer Copyright (C) 1996-1999.

#include "mitto/dom/execution_context.h"

#include <stdint.h>

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "base/auto_reset.h"
#include "base/base64.h"
#include "base/check.h"
#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_window.h"
#include "mitto/bindings/v8_worker_global_scope.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/blob_url_registry.h"
#include "mitto/dom/body_stream_buffer.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/dom_timer.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/fetch_loader.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/headers.h"
#include "mitto/dom/local_scheme_fetch.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/preloaded_fetch.h"
#include "mitto/dom/readable_stream_bytes_consumer.h"
#include "mitto/dom/request.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/script_forbidden_scope.h"
#include "mitto/dom/subresource_integrity.h"
#include "mitto/dom/trusted_types_util.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/dom/worker_global_scope.h"
#include "mitto/dom/xsl_style_sheet_resource.h"
#include "mitto/url_user_info.h"
#include "url/url_constants.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace {

// The context's embedder data that holds the execution context bound to it.
// Index 0 is Chrome's debugger's, 1 the interface objects it made, 2 whether
// it is a secure context and 3 whether it is cross-origin isolated
// (per_context_data.cc).
constexpr int kBoundExecutionContextIndex = 4;

// The string's code units as bytes, or nullopt if one is beyond Latin-1.
std::optional<std::string> ToLatin1(const std::u16string& text) {
  std::string bytes;
  bytes.reserve(text.size());
  for (const char16_t c : text) {
    if (c > 0xFF) {
      return std::nullopt;
    }
    bytes.push_back(static_cast<char>(c));
  }
  return bytes;
}

}  // namespace

// static
ExecutionContext& ExecutionContext::Current() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  ExecutionContext* const context = From(isolate, isolate->GetCurrentContext());
  CHECK(context);
  return *context;
}

// static
ExecutionContext& ExecutionContext::OfReceiver() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  ExecutionContext* const context =
      From(isolate, bindings::ReceiverRealmScope::CreationContext(isolate));
  return context ? *context : Current();
}

// static
ExecutionContext* ExecutionContext::From(v8::Isolate* isolate,
                                         v8::Local<v8::Context> context) {
  if (context->GetNumberOfEmbedderDataFields() >
      static_cast<uint32_t>(kBoundExecutionContextIndex)) {
    const v8::Local<v8::Data> data =
        context->GetEmbedderDataV2(kBoundExecutionContextIndex);
    if (data->IsValue() && data.As<v8::Value>()->IsExternal()) {
      return static_cast<ExecutionContext*>(
          data.As<v8::External>()->Value(v8::kExternalPointerTypeTagDefault));
    }
  }
  if (Window* const window =
          bindings::V8Window::ToWrappable(isolate, context->Global())) {
    return window;
  }
  return bindings::V8WorkerGlobalScope::ToWrappable(isolate, context->Global());
}

// static
bool ExecutionContext::IsCallbackRunnable(v8::Isolate* isolate,
                                          v8::Local<v8::Context> relevant,
                                          const ExecutionContext* incumbent) {
  const ExecutionContext* const relevant_context = From(isolate, relevant);
  if (!relevant_context || !relevant_context->HasContext()) {
    return false;
  }
  return !incumbent || incumbent->HasContext();
}

// static
bool ExecutionContext::IsCallbackRunnableInContexts(
    v8::Isolate* isolate,
    v8::Local<v8::Context> relevant,
    v8::Local<v8::Context> incumbent) {
  return IsCallbackRunnable(
      isolate, relevant,
      incumbent.IsEmpty() ? nullptr : From(isolate, incumbent));
}

// static
ExecutionContext* ExecutionContext::Incumbent(v8::Isolate* isolate) {
  return isolate->InContext() ? From(isolate, isolate->GetIncumbentContext())
                              : nullptr;
}

// static
v8::MaybeLocal<v8::Context> ExecutionContext::V8ContextOf(
    v8::Isolate* isolate,
    ExecutionContext* execution_context) {
  if (!execution_context) {
    return v8::MaybeLocal<v8::Context>();
  }
  if (execution_context->IsWindow()) {
    return static_cast<Window*>(execution_context)
        ->ContextOfGlobalProxy(isolate);
  }
  if (execution_context->IsWorklet()) {
    return execution_context->V8Context(isolate);
  }
  return isolate->GetCurrentContext();
}

CallbackRealms::CallbackRealms() = default;

CallbackRealms::CallbackRealms(v8::Isolate* isolate,
                               v8::Local<v8::Object> callback)
    : incumbent_(ExecutionContext::Incumbent(isolate)) {
  had_incumbent_ = incumbent_.Get() != nullptr;
  v8::Local<v8::Context> creation_context;
  if (callback->GetCreationContext(isolate).ToLocal(&creation_context)) {
    relevant_ = ExecutionContext::From(isolate, creation_context);
  }
  had_relevant_ = relevant_.Get() != nullptr;
}

CallbackRealms::CallbackRealms(const CallbackRealms&) = default;
CallbackRealms& CallbackRealms::operator=(const CallbackRealms&) = default;
CallbackRealms::~CallbackRealms() = default;

bool CallbackRealms::IsRunnable() const {
  const auto alive = [](bool had, ExecutionContext* context) {
    return !had || (context && context->HasContext());
  };
  return alive(had_relevant_, relevant_.Get()) &&
         alive(had_incumbent_, incumbent_.Get());
}

// static
void ExecutionContext::ThrowCallbackNotRunnable(
    v8::Isolate* isolate,
    v8::Local<v8::Context> relevant) {
  const v8::Context::Scope relevant_scope(relevant);
  isolate->ThrowException(v8::Exception::Error(v8::String::NewFromUtf8Literal(
      isolate, "The provided callback is no longer runnable.")));
}

void ExecutionContext::BindToContext(v8::Isolate* isolate,
                                     v8::Local<v8::Context> context) {
  context->SetEmbedderDataV2(
      kBoundExecutionContextIndex,
      v8::External::New(isolate, this, v8::kExternalPointerTypeTagDefault));
  ApplyCodeGenerationFromStrings(isolate, context);
}

void ExecutionContext::SetCodeGenerationFromStrings(
    bool allowed,
    const std::u16string& error_message,
    const std::u16string& wasm_error_message) {
  code_generation_from_strings_allowed_ = allowed;
  code_generation_error_message_ = error_message;
  wasm_code_generation_error_message_ = wasm_error_message;
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  if (!isolate) {
    return;
  }
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  if (V8ContextOf(isolate, this).ToLocal(&context) &&
      From(isolate, context) == this) {
    ApplyCodeGenerationFromStrings(isolate, context);
  }
}

void ExecutionContext::ApplyCodeGenerationFromStrings(
    v8::Isolate* isolate,
    v8::Local<v8::Context> context) const {
  context->AllowCodeGenerationFromStrings(
      code_generation_from_strings_allowed_);
  context->SetErrorMessageForCodeGenerationFromStrings(
      bindings::ToV8String(isolate, code_generation_error_message_));
  context->SetErrorMessageForWasmCodeGeneration(
      bindings::ToV8String(isolate, wasm_code_generation_error_message_));
}

ExecutionContext::HeldTask::HeldTask() = default;
ExecutionContext::HeldTask::HeldTask(HeldTask&&) = default;
ExecutionContext::HeldTask& ExecutionContext::HeldTask::operator=(HeldTask&&) =
    default;
ExecutionContext::HeldTask::~HeldTask() = default;

void ExecutionContext::HoldTask(TaskType type,
                                base::OnceClosure task,
                                bool delayed) {
  HeldTask held;
  held.type = type;
  held.task = std::move(task);
  held.delayed = delayed;
  held_tasks_.push_back(std::move(held));
}

void ExecutionContext::HoldTaskOf(
    scoped_refptr<base::SingleThreadTaskRunner> runner,
    base::OnceClosure task,
    bool delayed) {
  HeldTask held;
  held.runner = std::move(runner);
  held.task = std::move(task);
  held.delayed = delayed;
  held_tasks_.push_back(std::move(held));
}

ExecutionContext::ExecutionContext() = default;
ExecutionContext::~ExecutionContext() = default;

ExecutionContext::PendingException::PendingException(
    v8::Global<v8::Value> exception,
    std::u16string text)
    : exception(std::move(exception)), text(std::move(text)) {}
ExecutionContext::PendingException::PendingException(PendingException&&) =
    default;
ExecutionContext::PendingException&
ExecutionContext::PendingException::operator=(PendingException&&) = default;
ExecutionContext::PendingException::~PendingException() = default;

ExecutionContext::ErrorEventState::ErrorEventState() = default;
ExecutionContext::ErrorEventState::~ErrorEventState() = default;

bool ExecutionContext::IsWindow() const {
  return false;
}

bool ExecutionContext::IsWorklet() const {
  return false;
}

v8::MaybeLocal<v8::Context> ExecutionContext::V8Context(v8::Isolate* isolate) {
  return ErrorEventTarget()->ToV8(isolate)->GetCreationContext(isolate);
}

namespace {

// MemoryCache::RemoveFragmentIdentifierIfNeeded(): an HTTP URL without its
// fragment, which a request's policies see, and any other URL as it is.
GURL RemoveFragmentIdentifierIfNeeded(const GURL& url) {
  if (!url.has_ref() || !url.SchemeIsHTTPOrHTTPS()) {
    return url;
  }
  GURL::Replacements no_fragment;
  no_fragment.ClearRef();
  return url.ReplaceComponents(no_fragment);
}

// CheckCSPForRequestInternal() of the policies of `check_header_type`.
bool CheckCSPForRequestInternal(
    ContentSecurityPolicy& csp,
    ContentSecurityPolicy::RequestContext request_context,
    const GURL& url,
    const RequestCSPOptions& options,
    ContentSecurityPolicy::CheckHeaderType check_header_type) {
  const GURL checked = RemoveFragmentIdentifierIfNeeded(url);
  // Both of one type, so that the request's metadata is not copied.
  const IntegrityMetadataSet none;
  return csp.AllowRequest(
      request_context, checked, options.nonce,
      options.integrity_metadata ? *options.integrity_metadata : none,
      options.parser_disposition,
      options.url_before_redirects ? *options.url_before_redirects : checked,
      options.redirect_status, options.reporting, check_header_type);
}

}  // namespace

void ExecutionContext::CheckCSPForRequest(
    ContentSecurityPolicy::RequestContext request_context,
    const GURL& url,
    const RequestCSPOptions& options) {
  CheckCSPForRequest(GetContentSecurityPolicy(), request_context, url, options);
}

bool ExecutionContext::AllowedByEnforcedCSP(
    ContentSecurityPolicy::RequestContext request_context,
    const GURL& url,
    const RequestCSPOptions& options) {
  return AllowedByEnforcedCSP(GetContentSecurityPolicy(), request_context, url,
                              options);
}

// static
void ExecutionContext::CheckCSPForRequest(
    ContentSecurityPolicy* csp,
    ContentSecurityPolicy::RequestContext request_context,
    const GURL& url,
    const RequestCSPOptions& options) {
  // A context without policies asks nothing, and copies no URL.
  if (!csp || csp->GetParsedPolicies().empty()) {
    return;
  }
  CheckCSPForRequestInternal(
      *csp, request_context, url, options,
      ContentSecurityPolicy::CheckHeaderType::kCheckReportOnly);
}

// static
bool ExecutionContext::AllowedByEnforcedCSP(
    ContentSecurityPolicy* csp,
    ContentSecurityPolicy::RequestContext request_context,
    const GURL& url,
    const RequestCSPOptions& options) {
  if (!csp || csp->GetParsedPolicies().empty()) {
    return true;
  }
  return CheckCSPForRequestInternal(
      *csp, request_context, url, options,
      ContentSecurityPolicy::CheckHeaderType::kCheckEnforce);
}

void ExecutionContext::ApplyInsecureRequestPolicy(uint8_t policy) {
  insecure_request_policy_ |= policy;
  // The set is a document's alone, and keyed by host, whatever the port.
  if ((policy & kUpgradeInsecureRequests) != 0 && IsWindow()) {
    const GURL url(Url());
    if (!url.host().empty()) {
      insecure_navigations_to_upgrade_.emplace(url.host());
    }
  }
}

void ExecutionContext::InheritInsecureRequestPolicy(
    const ExecutionContext& from) {
  insecure_request_policy_ = from.insecure_request_policy_;
  insecure_navigations_to_upgrade_.insert(
      from.insecure_navigations_to_upgrade_.begin(),
      from.insecure_navigations_to_upgrade_.end());
}

bool ExecutionContext::HttpsStateModern() const {
  // CalculateHttpsState() of the origin itself, which an opaque one fails.
  const url::Origin origin = GetSecurityOrigin();
  return !origin.opaque() && origin.scheme() == url::kHttpsScheme;
}

bool ExecutionContext::BlocksCredentialedSubresource(const GURL& url) const {
  return HasUserInfo(url) &&
         IsBlockedCredentialedSubresource(url, UserInfoOf(GURL(Url())),
                                          GetSecurityOrigin());
}

// static
bool ExecutionContext::BlocksDanglingMarkup(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS() &&
         url.parsed_for_possibly_invalid_spec().potentially_dangling_markup;
}

void ExecutionContext::AddBlockedResourceTiming(
    const GURL& url,
    const std::u16string& initiator_type,
    bool render_blocking) {
  // ResourceFetcher::PopulateAndAddResourceTimingInfo(), with no response.
  ResourceTimingInfo info;
  info.name = base::UTF8ToUTF16(url.possibly_invalid_spec());
  info.start_time = base::TimeTicks::Now();
  info.response_end = info.start_time;
  info.render_blocking_status = render_blocking;
  RunInContext(this, [&] {
    Performance()->AddResourceTiming(std::move(info), initiator_type);
  });
}

void ExecutionContext::SetStart(const PageStart& start,
                                const PageConnection& connection) {
  start_ = start;
  connection_ = connection;
}

void ExecutionContext::ReportError(v8::Local<v8::Value> e) {
  // UniversalGlobalScope::reportError(): in the relevant realm of the
  // receiver, this, whose ScriptState Blink calls it with, so that this's
  // error event fires whichever realm's function was called, and nothing
  // once its context has gone. V8ScriptRunner::ReportException(), with V8's
  // message of `e`, which says where an error was made, and else where
  // reportError() was called.
  if (!HasContext()) {
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Context::Scope receiver_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  bindings::ReportException(isolate, e);
}

void ExecutionContext::AddConsoleMessage(ConsoleLevel level, std::string text) {
  if (console_sink_) {
    console_sink_.Run(level, std::move(text));
  }
}

bool ExecutionContext::AllowStringTimer(std::u16string_view handler) {
  return GetContentSecurityPolicy()->AllowEval(
      ContentSecurityPolicy::ReportingDisposition::kReport,
      ContentSecurityPolicy::ExceptionStatus::kWillNotThrowException, handler);
}

int32_t ExecutionContext::SetTimeout(
    v8::Local<v8::Function> handler,
    int32_t timeout,
    const std::vector<v8::Local<v8::Value>>& arguments) {
  return timers_ ? timers_->SetTimeout(handler, timeout, arguments) : 0;
}

int32_t ExecutionContext::SetTimeout(
    const bindings::TrustedString& trusted_handler,
    int32_t timeout,
    const std::vector<v8::Local<v8::Value>>& arguments,
    bindings::ExceptionState& exception_state) {
  // DOMTimer::setTimeout(): Trusted Types hold the string first, as Chrome
  // does before the timer's other checks.
  std::u16string compliant;
  const std::u16string& handler = TrustedTypesCheckFor(
      bindings::TrustedString::Type::kScript, trusted_handler, this,
      IsWindow() ? "Window" : "WorkerGlobalScope", "setTimeout", compliant,
      exception_state);
  if (exception_state.HadException()) {
    return 0;
  }
  // DOMTimer's IsAllowed(): then the context's policies, which report a string
  // that they refuse, as an eval that throws nothing.
  if (!timers_ || !AllowStringTimer(handler)) {
    return 0;
  }
  // As Chrome, a string handler gets none of the arguments.
  return timers_ ? timers_->SetTimeout(handler, timeout) : 0;
}

void ExecutionContext::ClearTimeout(int32_t handle) {
  if (timers_) {
    timers_->Clear(handle);
  }
}

int32_t ExecutionContext::SetInterval(
    v8::Local<v8::Function> handler,
    int32_t timeout,
    const std::vector<v8::Local<v8::Value>>& arguments) {
  return timers_ ? timers_->SetInterval(handler, timeout, arguments) : 0;
}

int32_t ExecutionContext::SetInterval(
    const bindings::TrustedString& trusted_handler,
    int32_t timeout,
    const std::vector<v8::Local<v8::Value>>& arguments,
    bindings::ExceptionState& exception_state) {
  std::u16string compliant;
  const std::u16string& handler = TrustedTypesCheckFor(
      bindings::TrustedString::Type::kScript, trusted_handler, this,
      IsWindow() ? "Window" : "WorkerGlobalScope", "setInterval", compliant,
      exception_state);
  if (exception_state.HadException()) {
    return 0;
  }
  if (!timers_ || !AllowStringTimer(handler)) {
    return 0;
  }
  return timers_ ? timers_->SetInterval(handler, timeout) : 0;
}

void ExecutionContext::ClearInterval(int32_t handle) {
  if (timers_) {
    timers_->Clear(handle);
  }
}

void ExecutionContext::SetTimers(DOMTimerCoordinator* timers) {
  timers_ = timers;
  if (timers) {
    return;
  }
  // The context goes, and with it the signals' timers and what else goes
  // with it, which run no script, as what Blink's NotifyContextDestroyed()
  // tells runs none.
  const ScriptForbiddenScope forbid_script;
  std::map<uint64_t, base::OnceClosure> signal_timers;
  signal_timers.swap(signal_timers_);
  for (auto& [id, cancel] : signal_timers) {
    std::move(cancel).Run();
  }
  std::map<uint64_t, base::OnceClosure> callbacks;
  callbacks.swap(context_destroyed_callbacks_);
  for (auto& [id, callback] : callbacks) {
    std::move(callback).Run();
  }
}

uint64_t ExecutionContext::AddContextDestroyedCallback(
    base::OnceClosure callback) {
  const uint64_t id = ++next_context_destroyed_callback_;
  context_destroyed_callbacks_.emplace(id, std::move(callback));
  return id;
}

void ExecutionContext::RemoveContextDestroyedCallback(uint64_t id) {
  context_destroyed_callbacks_.erase(id);
}

uint64_t ExecutionContext::AddStopLoadingCallback(base::OnceClosure callback) {
  const uint64_t id = ++next_stop_loading_callback_;
  stop_loading_callbacks_.emplace(id, std::move(callback));
  return id;
}

void ExecutionContext::RemoveStopLoadingCallback(uint64_t id) {
  stop_loading_callbacks_.erase(id);
}

std::map<uint64_t, base::OnceClosure>
ExecutionContext::TakeStopLoadingCallbacks() {
  return std::exchange(stop_loading_callbacks_, {});
}

void ExecutionContext::RunStopLoadingForWindow(
    std::map<uint64_t, base::OnceClosure> callbacks) {
  const base::AutoReset<bool> stopping(&stopping_for_window_, true);
  for (auto& [id, callback] : callbacks) {
    std::move(callback).Run();
  }
}

void ExecutionContext::StopLoading() {
  std::map<uint64_t, base::OnceClosure> callbacks;
  callbacks.swap(stop_loading_callbacks_);
  for (auto& [id, callback] : callbacks) {
    std::move(callback).Run();
  }
}

uint64_t ExecutionContext::AddSignalTimer(base::OnceClosure cancel) {
  const uint64_t id = ++next_signal_timer_;
  signal_timers_.emplace(id, std::move(cancel));
  return id;
}

void ExecutionContext::RemoveSignalTimer(uint64_t id) {
  signal_timers_.erase(id);
}

size_t ExecutionContext::TimerCount() const {
  return (timers_ ? timers_->size() : 0) + signal_timers_.size();
}

namespace {

// A queued microtask's callback, and the realms that it came from.
struct QueuedMicrotask {
  QueuedMicrotask(v8::Isolate* isolate, v8::Local<v8::Function> callback)
      : callback(isolate, callback), realms(isolate, callback) {}

  v8::Global<v8::Function> callback;
  CallbackRealms realms;
};

}  // namespace

void ExecutionContext::QueueMicrotask(v8::Local<v8::Function> callback) {
  // Blink queues a microtask of its own, which calls the callback and reports
  // what it throws with where it was thrown, where V8's own microtask of a
  // function would report where an error was made.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  isolate->EnqueueMicrotask(&RunQueuedMicrotask,
                            new QueuedMicrotask(isolate, callback));
}

// static
void ExecutionContext::RunQueuedMicrotask(void* data) {
  // V8VoidFunction::InvokeAndReportException(), with undefined for `this`.
  const std::unique_ptr<QueuedMicrotask> held(
      static_cast<QueuedMicrotask*>(data));
  // Not one of a realm, or given by one, whose context has gone.
  if (!held->realms.IsRunnable()) {
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Function> callback = held->callback.Get(isolate);
  v8::Local<v8::Context> context;
  if (!callback->GetCreationContext(isolate).ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  // Not once the context has gone.
  ExecutionContext* const execution_context = From(isolate, context);
  if (!execution_context || !execution_context->HasContext()) {
    return;
  }
  // CallbackInvokeHelper: the realm that queued the callback is the backup
  // incumbent of what it calls, as a timer's is, so that a bound function,
  // with no script of a page's on the stack, takes it. The microtasks that
  // the callback queues run after it, in the checkpoint that runs it, as
  // V8ScriptRunner's MicrotasksScope runs none within a checkpoint.
  std::optional<v8::Context::BackupIncumbentScope> incumbent_scope;
  if (v8::Local<v8::Context> incumbent_context;
      V8ContextOf(isolate, held->realms.incumbent())
          .ToLocal(&incumbent_context)) {
    incumbent_scope.emplace(incumbent_context);
  }
  const v8::TryCatch try_catch(isolate);
  if (callback->Call(context, v8::Undefined(isolate), 0, nullptr).IsEmpty() &&
      try_catch.HasCaught() && try_catch.CanContinue()) {
    bindings::ReportException(isolate, try_catch.Exception(),
                              try_catch.Message());
  }
}

// Upstream: third_party/blink/renderer/core/fetch/global_fetch.cc
// Upstream: third_party/blink/renderer/core/fetch/fetch_manager.cc
v8::Local<v8::Promise> ExecutionContext::Fetch(
    const bindings::RequestOrUSVString& input,
    const bindings::RequestInit& init,
    bindings::ExceptionState& exception_state) {
  // GlobalFetch's ScopedFetcher: a context that the Page has let go, such as
  // a detached frame's window, whose fetch() a script kept, fetches nothing.
  if (!HasContext()) {
    exception_state.ThrowTypeError("The global scope is shutting down.");
    return v8::Local<v8::Promise>();
  }
  // A blob: URL resolves in this context's partition, as Blink gives fetch()
  // its receiver's ScriptState, though a script error and the promise are of
  // the realm of the fetch() that was called, as the bindings leave them.
  Request* const request = Request::Create(input, init, *this, exception_state);
  if (!request) {
    return v8::Local<v8::Promise>();
  }
  // The request's body goes to the fetch, and the Request keeps one that is
  // used, as Blink's PassRequestData() leaves it.
  BodyStreamBuffer* const body = request->PassBody(exception_state);
  if (exception_state.HadException()) {
    return v8::Local<v8::Promise>();
  }
  // A script that making the Request ran, such as a body's conversion to a
  // string, may have let the context go, which ScopedFetcher checks again.
  if (!HasContext()) {
    exception_state.ThrowTypeError("The global scope is shutting down.");
    return v8::Local<v8::Promise>();
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(context).ToLocal(&resolver)) {
    return v8::Local<v8::Promise>();
  }
  // A request whose signal has aborted rejects with its reason, before any
  // check of where it goes.
  AbortSignal* const signal = request->Signal();
  if (signal->Aborted()) {
    std::ignore = resolver->Reject(context, signal->Reason());
    return resolver->GetPromise();
  }
  const GURL& url = request->url();
  // FetchLoaderBase::Start(): "should fetching |request| be blocked as content
  // security returns blocked", a network error, which the console tells,
  // before anything else holds the request.
  if (ContentSecurityPolicy* const csp = GetContentSecurityPolicy();
      csp &&
      !csp->AllowConnectToSource(
          url, url, ContentSecurityPolicy::RedirectStatus::kNoRedirect)) {
    AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Fetch API cannot load ", ElidedUrl(url),
                      ". Refused to connect because it violates the "
                      "document's Content Security Policy."}));
    std::ignore = resolver->Reject(
        context, v8::Exception::TypeError(v8::String::NewFromUtf8Literal(
                     isolate, "Failed to fetch")));
    return resolver->GetPromise();
  }
  // A request that the document refuses as it freezes fails from a task, which
  // waits for the document to come back.
  // A request that its scheme and mode let reach the ResourceFetcher, as
  // below, is held to the report-only policies again there, before
  // FrameFetchContext refuses it and says so in the console: a data: URL's, a
  // blob: URL's that the context may read or that goes as no-cors and follows
  // redirects, and an HTTP one that is of the context's origin or goes in a
  // mode that may leave it.
  if (IsWindow() && !request->keepalive() &&
      static_cast<Window*>(this)->GetDocument().FreezingInProgress()) {
    const bool cross_origin = !GetSecurityOrigin().IsSameOriginWith(url);
    const bool may_leave_origin =
        request->mode() != FetchMode::kSameOrigin &&
        (request->mode() != FetchMode::kNoCors ||
         request->redirect_mode() == FetchRedirectMode::kFollow);
    const bool reaches_fetcher =
        url.SchemeIs(url::kDataScheme) ||
        (url.SchemeIs(url::kBlobScheme)
             ? BlobUrlRegistry::Get().OriginOf(url).IsSameOriginWith(
                   GetSecurityOrigin()) ||
                   (request->mode() == FetchMode::kNoCors &&
                    request->redirect_mode() == FetchRedirectMode::kFollow)
             : url.SchemeIsHTTPOrHTTPS() &&
                   (!cross_origin || may_leave_origin));
    if (reaches_fetcher) {
      CheckCSPForRequest(ContentSecurityPolicy::RequestContext::kFetch, url);
    }
  }
  if (IsWindow() && !request->keepalive() &&
      static_cast<Window*>(this)->GetDocument().RefusesRequestWhileFreezing(
          url)) {
    PostTaskInContext(
        this, TaskType::kNetworking,
        base::BindOnce(
            [](v8::Isolate* isolate,
               v8::Global<v8::Promise::Resolver> resolver) {
              const v8::HandleScope handle_scope(isolate);
              std::ignore = resolver.Get(isolate)->Reject(
                  isolate->GetCurrentContext(),
                  v8::Exception::TypeError(v8::String::NewFromUtf8Literal(
                      isolate, "Failed to fetch")));
            },
            base::Unretained(isolate),
            v8::Global<v8::Promise::Resolver>(isolate, resolver)));
    return resolver->GetPromise();
  }
  // A data: or a blob: URL, which Chrome answers without its network service,
  // as Blink's FetchManager::Loader::PerformSchemeFetch() fetches it.
  if (url.SchemeIs(url::kDataScheme) || url.SchemeIs(url::kBlobScheme)) {
    // SecurityOrigin::CanReadContent() as the fetch starts: a blob:null URL's
    // origin is that of the context that made it while the renderer maps it,
    // so not once revoked, while the blob may be gone or of another partition
    // and fail at the browser's loader.
    const bool readable = url.SchemeIs(url::kDataScheme) ||
                          BlobUrlRegistry::Get().OriginOf(url).IsSameOriginWith(
                              GetSecurityOrigin());
    // FetchLoaderBase::Start(): a blob: URL of another origin is a network
    // error at once in mode same-origin, and in mode cors, whose scheme does
    // not support the Fetch API, so an abort after fetch() returns changes
    // nothing.
    const bool not_followed =
        request->redirect_mode() != FetchRedirectMode::kFollow;
    if (!readable && request->mode() == FetchMode::kNoCors && not_followed) {
      AddRedirectModeError(request->url());
    }
    if (!readable && (request->mode() != FetchMode::kNoCors || not_followed)) {
      std::ignore = resolver->Reject(
          context, v8::Exception::TypeError(v8::String::NewFromUtf8Literal(
                       isolate, "Failed to fetch")));
      return resolver->GetPromise();
    }
    // A stream body goes nowhere, but an abort cancels it, as the Fetch
    // Standard's abort steps cancel a request's body that is readable. A
    // blob: URL's fetch takes Blink's HTTP fetch, which locks the stream with
    // a reader of its own, though the Page's blob reads none of it; a data:
    // URL's does not.
    ReadableStream* const stream =
        body && body->IsMadeFromReadableStream() ? body->Stream() : nullptr;
    BytesConsumer* const upload_body =
        stream && url.SchemeIs(url::kBlobScheme)
            ? bindings::MakeGarbageCollected<ReadableStreamBytesConsumer>(
                  isolate, stream)
            : nullptr;
    auto loader = std::make_unique<FetchLoader>(isolate, context, resolver,
                                                /*credentials=*/false, signal,
                                                upload_body, stream);
    loader->SetModes(request->redirect_mode(), request->integrity(),
                     request->url());
    // ResourceFetcher holds a data: or blob: URL's fetch to the report-only
    // policies again too, before it answers it, and CanRequest() blocks it if
    // it is mixed content, as a worker's blob: URL of an opaque origin is,
    // which is not potentially trustworthy: a blocked request, with an entry
    // of its own. It refuses first one of another origin, which the context
    // may not show, so no mixed content holds that.
    CheckCSPForRequest(ContentSecurityPolicy::RequestContext::kFetch, url);
    if (url.SchemeIsBlob() && CanDisplaySubresource(GetSecurityOrigin(), url) &&
        MixedContentChecker::ShouldBlockFetch(
            *this, ContentSecurityPolicy::RequestContext::kFetch, url, url,
            ContentSecurityPolicy::ReportingDisposition::kReport)) {
      AddBlockedResourceTiming(url, u"fetch", /*render_blocking=*/false);
      LocalSchemeFetch::Start(LocalSchemeFetch::AnswerBlocked(),
                              std::move(loader), *this);
      return resolver->GetPromise();
    }
    if (Resource* const preload = MatchFetchPreload(*request, url)) {
      PreloadedFetch::Start(*preload, std::move(loader), *this);
      return resolver->GetPromise();
    }
    LocalSchemeFetch::Answer answer;
    if (url.SchemeIs(url::kDataScheme)) {
      // A data: URL's content can always be read, whatever the mode.
      answer = LocalSchemeFetch::AnswerDataUrl(url, request->Method());
    } else if (!readable) {
      // A blob: URL of another origin in mode no-cors: the network error
      // that the browser's partition check gives, since another origin's
      // blob is of another storage key.
      answer = LocalSchemeFetch::AnswerRefusedBlobUrl();
    } else {
      answer = LocalSchemeFetch::AnswerBlobUrl(
          url, request->blob_url_handle(), request->Method(),
          request->GetHeaders()->GetValue("range"));
    }
    LocalSchemeFetch::Start(std::move(answer), std::move(loader), *this);
    return resolver->GetPromise();
  }
  const url::Origin document_origin = GetSecurityOrigin();
  // A cross-origin request of mode same-origin fails before anything goes, as
  // CorsURLLoader fails it. One that needs a CORS preflight goes to the
  // Session, which makes the preflight first.
  const bool cross_origin = !document_origin.IsSameOriginWith(request->url());
  Fetcher* const fetcher = GetFetcher();
  if (!fetcher || (cross_origin && request->mode() == FetchMode::kSameOrigin)) {
    std::ignore = resolver->Reject(
        context, v8::Exception::TypeError(v8::String::NewFromUtf8Literal(
                     isolate, "Failed to fetch")));
    return resolver->GetPromise();
  }
  // The Fetch Standard's main fetch: a cross-origin request of mode no-cors
  // that would not follow a redirect is a network error before anything
  // goes, as Blink's FetchLoaderBase::Start() makes it.
  if (cross_origin && request->mode() == FetchMode::kNoCors &&
      request->redirect_mode() != FetchRedirectMode::kFollow) {
    AddRedirectModeError(request->url());
    std::ignore = resolver->Reject(
        context, v8::Exception::TypeError(v8::String::NewFromUtf8Literal(
                     isolate, "Failed to fetch")));
    return resolver->GetPromise();
  }
  FetchRequestData data;
  // A body of bytes that a script gave whole goes as they are. A stream's
  // goes as the Session reads it, through a reader of its own that locks it
  // now, as Blink's DrainAsChunkedDataPipeGetter() does: a chunked upload,
  // which goes only over HTTP/2 or HTTP/3.
  BytesConsumer* upload_body = nullptr;
  if (body && request->Method() != "GET" && request->Method() != "HEAD") {
    data.body = body->DrainAsBytes(exception_state);
    if (exception_state.HadException()) {
      return v8::Local<v8::Promise>();
    }
    if (!data.body && body->IsMadeFromReadableStream()) {
      upload_body = bindings::MakeGarbageCollected<ReadableStreamBytesConsumer>(
          isolate, body->Stream());
      data.streams_body = true;
    }
  }
  // One of only the cache whose stream body made its mode cors fails, with
  // the stream locked, and the Session takes it from no page.
  if (request->cache_mode() == FetchCacheMode::kOnlyIfCached &&
      request->mode() != FetchMode::kSameOrigin) {
    std::ignore = resolver->Reject(
        context, v8::Exception::TypeError(v8::String::NewFromUtf8Literal(
                     isolate, "Failed to fetch")));
    return resolver->GetPromise();
  }
  data.method = request->Method();
  data.url = request->url().spec();
  data.headers = request->GetHeaders()->ToLines();
  // A fetch's own are mode cors and credentials same-origin.
  if (request->mode() != FetchMode::kCors) {
    data.mode = request->mode();
  }
  if (request->credentials() != FetchCredentialsMode::kSameOrigin) {
    data.credentials = request->credentials();
  }
  // A referrer that is no HTTP or HTTPS URL, such as a blob: URL, sends none,
  // as SecurityPolicy::GenerateReferrer() has it.
  data.referrer = request->referrer();
  if (data.referrer != kClientReferrer &&
      !GURL(data.referrer).SchemeIsHTTPOrHTTPS()) {
    data.referrer = kNoReferrer;
  }
  data.referrer_policy =
      request->referrer_policy() == FetchReferrerPolicy::kDefault
          ? GetReferrerPolicy()
          : request->referrer_policy();
  data.priority = ComputeFetchPriority(/*lazy=*/false, request->priority(),
                                       /*render_blocking=*/false);
  data.keepalive = request->keepalive();
  data.cache_mode = request->cache_mode();
  data.redirect_mode = request->redirect_mode();
  // FetchManager::Loader::PerformHTTPFetch(): SetUseStreamOnResponse().
  data.use_stream_on_response = true;
  // FetchManager::Loader::PerformHTTPFetch(): SetFetchIntegrity().
  data.expected_public_keys = ExpectedPublicKeysOf(
      ParseIntegrityAttribute(request->integrity(), /*messages=*/nullptr));
  auto loader = std::make_unique<FetchLoader>(
      isolate, context, resolver,
      /*credentials=*/request->credentials() == FetchCredentialsMode::kInclude,
      signal, upload_body, upload_body ? body->Stream() : nullptr);
  loader->SetModes(request->redirect_mode(), request->integrity(),
                   request->url());
  // Its ResourceFetcher holds it to the report-only policies again before
  // anything else, a preload's match too. A URL of a scheme that the Fetch
  // API does not support never reaches it. Then upgrade-insecure-requests
  // upgrades it, and CanRequest() holds the URL that it goes to to the mode
  // same-origin and to the enforced policies again, which an upgraded URL may
  // fail where its http: URL passed, as an http: URL of the context's origin
  // goes to another, and a source of an http: URL with its port matches no
  // https: URL of that port (CheckCSPSource()). Then it blocks it if it is
  // mixed content, and last if it may be dangling markup. Each fails it as a
  // blocked request: its entry comes now, and its failure from a task, which
  // an abort right after it beats. A preload matches the URL that the
  // request goes to.
  GURL upgraded = url;
  if (url.SchemeIsHTTPOrHTTPS()) {
    CheckCSPForRequest(ContentSecurityPolicy::RequestContext::kFetch, url);
    data.upgrade_if_insecure = MixedContentChecker::UpgradeInsecureRequest(
        *this, ContentSecurityPolicy::RequestContext::kFetch, upgraded);
    data.url = upgraded.spec();
    if ((request->mode() == FetchMode::kSameOrigin &&
         !CanRequestInModeSameOrigin(*this, upgraded)) ||
        !AllowedByEnforcedCSP(ContentSecurityPolicy::RequestContext::kFetch,
                              upgraded) ||
        MixedContentChecker::ShouldBlockFetch(
            *this, ContentSecurityPolicy::RequestContext::kFetch, upgraded,
            upgraded, ContentSecurityPolicy::ReportingDisposition::kReport) ||
        BlocksDanglingMarkup(upgraded)) {
      AddBlockedResourceTiming(upgraded, u"fetch", /*render_blocking=*/false);
      LocalSchemeFetch::Start(LocalSchemeFetch::AnswerBlocked(),
                              std::move(loader), *this);
      return resolver->GetPromise();
    }
  }
  if (Resource* const preload = MatchFetchPreload(*request, upgraded)) {
    PreloadedFetch::Start(*preload, std::move(loader), *this);
    return resolver->GetPromise();
  }
  fetcher->Fetch(std::move(data), std::move(loader));
  return resolver->GetPromise();
}

void ExecutionContext::AddRedirectModeError(const GURL& url) {
  AddConsoleMessage(
      ConsoleLevel::kError,
      base::StrCat({"Fetch API cannot load ", ElidedUrl(url),
                    ". Request mode is \"no-cors\" but the redirect mode "
                    "is not \"follow\"."}));
}

Resource* ExecutionContext::MatchFetchPreload(const Request& request,
                                              const GURL& url) {
  // No keepalive, and only the default cache and redirect modes and no
  // integrity, where Blink's MatchPreload() and DetermineRevalidationPolicy()
  // also reuse a preload.
  if (request.keepalive() || request.cache_mode() != FetchCacheMode::kDefault ||
      request.redirect_mode() != FetchRedirectMode::kFollow ||
      !request.integrity().empty()) {
    return nullptr;
  }
  return MatchFetchPreload(
      request.Method(), url, request.mode(), request.credentials(),
      [&](std::string_view name) {
        return request.GetHeaders()->GetValue(name).has_value();
      });
}

Resource* ExecutionContext::MatchFetchPreload(
    std::string_view method,
    const GURL& url,
    FetchMode mode,
    FetchCredentialsMode credentials,
    base::FunctionRef<bool(std::string_view)> has_header) {
  // A window's GET takes what a link preloaded as fetch, as Blink's
  // ThreadableLoader asks the document's ResourceFetcher for a resource of
  // type kRaw, with what Resource::CanReuse() wants of the request beside its
  // mode and credentials mode: no header of a conditional request. A data: or
  // a blob: URL's too, which Blink fetches through the same, so a preload of a
  // blob: URL serves a fetch after the URL is revoked.
  if (!IsWindow() || !GetTasks() || method != "GET" ||
      std::ranges::any_of(std::to_array<std::string_view>(
                              {"if-match", "if-modified-since", "if-none-match",
                               "if-range", "if-unmodified-since"}),
                          has_header)) {
    return nullptr;
  }
  FetchParameters params;
  params.url = url;
  params.type = ResourceType::kRaw;
  params.mode = mode;
  params.credentials = credentials;
  return static_cast<Window*>(this)->GetDocument().Fetcher().MatchPreload(
      params);
}

// Upstream: third_party/blink/renderer/platform/wtf/text/base64.cc
std::u16string ExecutionContext::Btoa(
    const std::u16string& data,
    bindings::ExceptionState& exception_state) {
  const std::optional<std::string> bytes = ToLatin1(data);
  if (!bytes) {
    exception_state.ThrowDOMException(
        "InvalidCharacterError",
        "The string to be encoded contains characters outside of the Latin1 "
        "range.");
    return {};
  }
  return base::ASCIIToUTF16(base::Base64Encode(*bytes));
}

// The Infra Standard's forgiving-base64 decode, as Blink's Base64Decode()
// runs it: modp_b64's forgiving policy, and again without ASCII whitespace if
// that fails, which base::Base64Decode() does the same way.
std::u16string ExecutionContext::Atob(
    const std::u16string& data,
    bindings::ExceptionState& exception_state) {
  const std::optional<std::string> bytes = ToLatin1(data);
  if (!bytes) {
    exception_state.ThrowDOMException(
        "InvalidCharacterError",
        "The string to be decoded contains characters outside of the Latin1 "
        "range.");
    return {};
  }
  std::string decoded;
  if (!base::Base64Decode(*bytes, &decoded,
                          base::Base64DecodePolicy::kForgiving)) {
    exception_state.ThrowDOMException(
        "InvalidCharacterError",
        "The string to be decoded is not correctly encoded.");
    return {};
  }
  // Each byte is a code unit, as Blink's String of the bytes is Latin-1.
  std::u16string text;
  text.reserve(decoded.size());
  for (const char byte : decoded) {
    text.push_back(static_cast<uint8_t>(byte));
  }
  return text;
}

}  // namespace mitto
