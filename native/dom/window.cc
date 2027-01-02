// Copyright (C) 2012, Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/window.h"

#include <stdint.h>

#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/idl_member_installer.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_window.h"
#include "mitto/dom/abort_signal.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/bar_prop.h"
#include "mitto/dom/cache_storage.h"
#include "mitto/dom/close_watcher.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/cookie_store.h"
#include "mitto/dom/crash_report_context.h"
#include "mitto/dom/crypto.h"
#include "mitto/dom/css_computed_style_declaration.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/document_named_properties.h"
#include "mitto/dom/dom_exception.h"
#include "mitto/dom/dom_file_system.h"
#include "mitto/dom/event.h"
#include "mitto/dom/fetch_later.h"
#include "mitto/dom/fetch_later_result.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/frame_navigation.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/headers.h"
#include "mitto/dom/highlight_registry.h"
#include "mitto/dom/history.h"
#include "mitto/dom/history_item.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/idb_factory.h"
#include "mitto/dom/idle_task_controller.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/intersection_observer_controller.h"
#include "mitto/dom/location.h"
#include "mitto/dom/media_query_list.h"
#include "mitto/dom/modulator.h"
#include "mitto/dom/navigation.h"
#include "mitto/dom/navigation_client.h"
#include "mitto/dom/navigator.h"
#include "mitto/dom/paint_worklet.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/performance.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/request.h"
#include "mitto/dom/resize_observer_controller.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/dom/scheduler.h"
#include "mitto/dom/screen.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/selection.h"
#include "mitto/dom/speech_synthesis.h"
#include "mitto/dom/storage.h"
#include "mitto/dom/storage_key.h"
#include "mitto/dom/style_media.h"
#include "mitto/dom/trusted_type_policy_factory.h"
#include "mitto/dom/viewport.h"
#include "mitto/dom/visual_viewport.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace {

// The host of SiteInfo::GetSiteForOrigin(): the registrable domain, or the
// host where there is none, such as an IP address or a public suffix, as
// AgentClusterKeyFor() keys a site-keyed agent cluster, without making its URL.
std::string SiteHostOf(const url::Origin& origin) {
  std::string site = net::registry_controlled_domains::GetDomainAndRegistry(
      origin.host(),
      net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
  return site.empty() ? origin.host() : site;
}

}  // namespace

// static
Window* Window::Create() {
  return bindings::MakeGarbageCollected<Window>();
}

// static
Window& Window::Current() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  Window* const window = From(isolate, isolate->GetCurrentContext());
  CHECK(window);
  return *window;
}

// static
Window& Window::OfReceiver() {
  ExecutionContext& context = ExecutionContext::OfReceiver();
  CHECK(context.IsWindow());
  return static_cast<Window&>(context);
}

// static
Window* Window::From(v8::Isolate* isolate, v8::Local<v8::Context> context) {
  ExecutionContext* const execution_context =
      ExecutionContext::From(isolate, context);
  return execution_context && execution_context->IsWindow()
             ? static_cast<Window*>(execution_context)
             : nullptr;
}

// static
Window* Window::Entered() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!isolate->InContext()) {
    return nullptr;
  }
  return From(isolate, isolate->GetEnteredOrMicrotaskContext());
}

// static
Window* Window::Incumbent() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!isolate->InContext()) {
    return nullptr;
  }
  return From(isolate, isolate->GetIncumbentContext());
}

// static
bool Window::AccessCheckCallback(v8::Local<v8::Context> accessing_context,
                                 v8::Local<v8::Object> accessed_object,
                                 v8::Local<v8::Value> data) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  Window* const accessing = From(isolate, accessing_context);
  Window* const accessed =
      bindings::V8Window::ToWrappable(isolate, accessed_object);
  return accessing && accessing->HasDocument() && accessed &&
         accessed->HasDocument() && CanAccess(*accessing, *accessed);
}

bool Window::CanAccess(const Window& accessing, const Window& target) {
  // SecurityOrigin::CanAccess(): of the same origin-domain, and of the same
  // agent cluster.
  const std::string* const accessing_domain =
      accessing.GetDocument().DomainSetInDom();
  const std::string* const target_domain =
      target.GetDocument().DomainSetInDom();
  if (!accessing_domain && !target_domain) {
    // Of the same origin, whose agent clusters are of their own origin, so
    // to be keyed alike and alike isolated by Document-Isolation-Policy,
    // without working out a site for each check.
    return accessing.GetSecurityOrigin() == target.GetSecurityOrigin() &&
           accessing.AgentClusterOriginKeyed() ==
               target.AgentClusterOriginKeyed() &&
           accessing.IsolatedByDocumentPolicy() ==
               target.IsolatedByDocumentPolicy();
  }
  // Where document.domain set either, both must have set the same domain, in
  // origins of the same scheme, whatever their hosts and ports, as
  // IsSameOriginDomainWith() has it; an opaque origin never sets one. Their
  // agent clusters must be one: alike keyed and isolated, of the same origin
  // where keyed by it, and else of one site, which two hosts that set one
  // domain need not be, as a host that is a public suffix itself, such as
  // s3.amazonaws.com, is its own site and may set amazonaws.com. The site is
  // worked out only for two hosts.
  const url::Origin accessing_origin = accessing.GetSecurityOrigin();
  const url::Origin target_origin = target.GetSecurityOrigin();
  if (!accessing_domain || !target_domain ||
      *accessing_domain != *target_domain || accessing_origin.opaque() ||
      target_origin.opaque() ||
      accessing_origin.scheme() != target_origin.scheme() ||
      accessing.AgentClusterOriginKeyed() != target.AgentClusterOriginKeyed() ||
      accessing.IsolatedByDocumentPolicy() !=
          target.IsolatedByDocumentPolicy()) {
    return false;
  }
  if (accessing.AgentClusterOriginKeyed()) {
    return accessing_origin == target_origin;
  }
  return accessing_origin.host() == target_origin.host() ||
         SiteHostOf(accessing_origin) == SiteHostOf(target_origin);
}

// static
bool Window::CanAccessFrame(const Window& accessing, const Window& target) {
  return CanAccessFrame(accessing, target, /*viewer=*/accessing);
}

// static
bool Window::CanAccessFrame(const Window& accessing,
                            const Window& target,
                            const Window& viewer) {
  // A domain that either shows `viewer` leaves CanAccess() to decide, which
  // refuses where the other is in another process and so has none there.
  if (accessing.DomainSeenFrom(viewer) || target.DomainSeenFrom(viewer)) {
    return accessing.HasDocument() && target.HasDocument() &&
           IsInSameProcess(accessing.Process(), target.Process()) &&
           CanAccess(accessing, target);
  }
  return accessing.GetSecurityOrigin().IsSameOriginWith(
      target.GetSecurityOrigin());
}

bool Window::CanAccessOriginOf(const GURL& url) const {
  return !(HasDocument() && GetDocument().DomainSetInDom()) &&
         GetSecurityOrigin().IsSameOriginWith(url::Origin::Create(url));
}

const std::string* Window::DomainSeenFrom(const Window& accessing) const {
  return HasDocument() && IsInSameProcess(accessing.Process(), Process())
             ? GetDocument().DomainSetInDom()
             : nullptr;
}

// static
void Window::FailedAccessCheckFor(v8::Isolate* isolate,
                                  v8::Local<v8::Object> holder) {
  const Window* const target = bindings::V8Window::ToWrappable(isolate, holder);
  // Throwing nothing could let a caller through, so a holder of no window
  // crashes, as in Blink.
  CHECK(target);
  FailedAccessCheckFor(isolate, *target);
}

// static
void Window::FailedAccessCheckFor(v8::Isolate* isolate, const Window& target) {
  const Window* const accessing = From(isolate, isolate->GetCurrentContext());
  // IsSameWindowAgentFactory(), which Blink asks of a target in the caller's
  // process: a Page's windows have one WindowAgentFactory, so only a window
  // that has lost its frame, such as that of a function kept from a removed
  // frame, is restricted. A window without its document yet, whose process
  // its origin tells, gets no message whatever the policy.
  const CrossDocumentAccessPolicy cross_document_access =
      !accessing || (accessing->frame_ && target.frame_) ||
              !accessing->HasDocument() || !target.HasDocument() ||
              !IsInSameProcess(accessing->Process(), target.Process())
          ? CrossDocumentAccessPolicy::kAllowed
          : CrossDocumentAccessPolicy::kDisallowed;
  std::u16string message = target.SanitizedCrossDomainAccessErrorMessage(
      accessing, cross_document_access);
  if (message.empty()) {
    // DOMException's default for a SecurityError.
    message =
        u"An attempt was made to break through the security policy of the "
        u"user agent.";
  }
  DOMException::Throw(
      isolate, u"SecurityError", message,
      target.CrossDomainAccessErrorMessage(accessing, cross_document_access));
}

std::u16string Window::SanitizedCrossDomainAccessErrorMessage(
    const Window* accessing,
    CrossDocumentAccessPolicy cross_document_access) const {
  // Nor for a script of a document that has no URL, a top-level initial
  // about:blank, whose window's Url() Blink finds null.
  if (!accessing || !accessing->HasDocument() || !frame_ ||
      accessing->GetDocument().UrlIsNull()) {
    return std::u16string();
  }
  if (cross_document_access == CrossDocumentAccessPolicy::kDisallowed) {
    return base::StrCat({u"Blocked a restricted frame with origin \"",
                         accessing->Origin(),
                         u"\" from accessing another frame."});
  }
  return base::StrCat({u"Blocked a frame with origin \"", accessing->Origin(),
                       u"\" from accessing a cross-origin frame."});
}

std::u16string Window::CrossDomainAccessErrorMessage(
    const Window* accessing,
    CrossDocumentAccessPolicy cross_document_access) const {
  if (!accessing || !accessing->HasDocument() || !frame_ || !HasDocument() ||
      accessing->GetDocument().UrlIsNull()) {
    return std::u16string();
  }
  const std::u16string message = base::StrCat(
      {u"Blocked a frame with origin \"", accessing->Origin(),
       u"\" from accessing a frame with origin \"", Origin(), u"\". "});
  // Where a sandbox makes an origin opaque, the origins of the frames' URLs,
  // as one of them is "null". A frame in another process than the caller's
  // has only its origin there, as Blink's RemoteDOMWindow has the origin that
  // its frame replicates, which is "null" for a sandboxed one. A read that a
  // script catches builds this too, so the URLs are parsed no more than once,
  // where Blink's KURL is parsed already: a data: URL holds its whole
  // document.
  const bool target_in_process =
      IsInSameProcess(accessing->Process(), Process());
  const bool target_sandboxed =
      GetDocument().IsSandboxed(SandboxFlags::kOrigin);
  const bool accessing_sandboxed =
      accessing->GetDocument().IsSandboxed(SandboxFlags::kOrigin);
  if (target_sandboxed || accessing_sandboxed) {
    const std::u16string sandbox_message = base::StrCat(
        {u"Sandbox access violation: Blocked a frame at \"",
         accessing->GetDocument().UrlOrigin(),
         u"\" from accessing a frame at \"",
         target_in_process ? GetDocument().UrlOrigin()
                           : base::UTF8ToUTF16(GetSecurityOrigin().Serialize()),
         u"\".  "});
    if (target_sandboxed && accessing_sandboxed) {
      return base::StrCat({sandbox_message,
                           u"Both frames are sandboxed and lack the "
                           u"\"allow-same-origin\" flag."});
    }
    if (target_sandboxed) {
      return base::StrCat({sandbox_message,
                           u"The frame being accessed is sandboxed and lacks "
                           u"the \"allow-same-origin\" flag."});
    }
    return base::StrCat({sandbox_message,
                         u"The frame requesting access is sandboxed and lacks "
                         u"the \"allow-same-origin\" flag."});
  }
  // The URLs' schemes, which say more than an opaque origin's, as for a
  // data: URL.
  const url::Origin accessing_origin = accessing->GetSecurityOrigin();
  const url::Origin target_origin = GetSecurityOrigin();
  if (accessing_origin.scheme() != target_origin.scheme()) {
    const std::u16string target_scheme =
        target_in_process ? std::u16string(GetDocument().UrlScheme())
                          : base::UTF8ToUTF16(target_origin.scheme());
    return base::StrCat({message,
                         u" The frame requesting access has a protocol of \"",
                         accessing->GetDocument().UrlScheme(),
                         u"\", the frame being accessed has a protocol of \"",
                         target_scheme, u"\". Protocols must match."});
  }
  // The domains that document.domain set, which a frame in another process
  // does not know of the target's, as Blink's RemoteDOMWindow's replicated
  // origin has none.
  const std::string* const accessing_domain =
      accessing->GetDocument().DomainSetInDom();
  const std::string* const target_domain = DomainSeenFrom(*accessing);
  if (accessing_domain && target_domain) {
    return base::StrCat(
        {message, u"The frame requesting access set \"document.domain\" to \"",
         base::UTF8ToUTF16(*accessing_domain),
         u"\", the frame being accessed set it to \"",
         base::UTF8ToUTF16(*target_domain),
         u"\". Both must set \"document.domain\" to the same value to allow "
         u"access."});
  }
  if (accessing_domain) {
    return base::StrCat(
        {message, u"The frame requesting access set \"document.domain\" to \"",
         base::UTF8ToUTF16(*accessing_domain),
         u"\", but the frame being accessed did not. Both must set "
         u"\"document.domain\" to the same value to allow access."});
  }
  if (target_domain) {
    return base::StrCat(
        {message, u"The frame being accessed set \"document.domain\" to \"",
         base::UTF8ToUTF16(*target_domain),
         u"\", but the frame requesting access did not. Both must set "
         u"\"document.domain\" to the same value to allow access."});
  }
  if (cross_document_access == CrossDocumentAccessPolicy::kDisallowed) {
    return base::StrCat(
        {message, u"The document-access policy denied access."});
  }
  // With no domain that document.domain set, an origin that may reach the
  // other's is the same, and the agent clusters differ.
  if (accessing_origin.IsSameOriginWith(target_origin)) {
    return base::StrCat(
        {message,
         u"The frames are same-origin but belong to different agent clusters, "
         u"possibly due to conflicting Document Isolation Policies."});
  }
  return base::StrCat({message, u"Protocols, domains, and ports must match."});
}

Window::Window() = default;
Window::~Window() = default;

const bindings::WrapperTypeInfo* Window::GetWrapperTypeInfo() const {
  return &bindings::V8Window::kWrapperTypeInfo;
}

void Window::Trace(cppgc::Visitor* visitor) const {
  WindowProperties::Trace(visitor);
  ExecutionContext::Trace(visitor);
  visitor->Trace(document_);
  visitor->Trace(performance_);
  visitor->Trace(navigator_);
  visitor->Trace(screen_);
  visitor->Trace(crash_report_);
  visitor->Trace(location_);
  visitor->Trace(history_);
  for (const cppgc::Member<BarProp>& bar : bars_) {
    visitor->Trace(bar);
  }
  visitor->Trace(visual_viewport_);
  visitor->Trace(viewport_);
  visitor->Trace(resize_observer_controller_);
  visitor->Trace(intersection_observer_controller_);
  visitor->Trace(style_media_);
  visitor->Trace(navigation_);
  visitor->Trace(modulator_);
  visitor->Trace(custom_elements_);
  visitor->Trace(highlights_);
  visitor->Trace(input_capabilities_);
  visitor->Trace(close_watcher_stack_);
  visitor->Trace(paint_worklet_);
  visitor->Trace(crypto_);
  visitor->Trace(scheduler_);
  visitor->Trace(cookie_store_);
  visitor->Trace(speech_synthesis_);
  visitor->Trace(caches_);
  visitor->Trace(trusted_types_);
  visitor->Trace(indexed_db_);
  visitor->Trace(local_storage_);
  visitor->Trace(session_storage_);
  visitor->Trace(current_event_);
  visitor->Trace(document_load_timing_);
}

// WindowIdleTasks::requestIdleCallback(): 0 once the context has gone.
uint32_t Window::RequestIdleCallback(
    v8::Local<v8::Function> callback,
    const bindings::IdleRequestOptions& options) {
  return idle_tasks_
             ? idle_tasks_->RequestIdleCallback(callback, options.timeout)
             : 0;
}

void Window::CancelIdleCallback(uint32_t handle) {
  if (idle_tasks_) {
    idle_tasks_->CancelIdleCallback(handle);
  }
}

size_t Window::IdleCallbackCount() const {
  return idle_tasks_ ? idle_tasks_->size() : 0;
}

// ScriptedAnimationController::RegisterFrameCallback(): 0 once the context has
// gone.
int32_t Window::RequestAnimationFrame(v8::Local<v8::Function> callback) {
  return animation_frames_
             ? animation_frames_->RequestAnimationFrame(callback,
                                                        /*legacy=*/false)
             : 0;
}

int32_t Window::WebkitRequestAnimationFrame(v8::Local<v8::Function> callback) {
  return animation_frames_
             ? animation_frames_->RequestAnimationFrame(callback,
                                                        /*legacy=*/true)
             : 0;
}

void Window::CancelAnimationFrame(int32_t handle) {
  if (animation_frames_) {
    animation_frames_->CancelAnimationFrame(handle);
  }
}

void Window::RequestLayoutInFrame(base::OnceClosure update) {
  if (animation_frames_) {
    animation_frames_->RequestLayout(std::move(update));
  }
}

void Window::RequestLayoutForChange(base::OnceClosure update) {
  if (animation_frames_) {
    animation_frames_->RequestLayoutForChange(std::move(update));
  }
}

void Window::RequestPostLifecycleSteps(base::OnceClosure steps) {
  if (animation_frames_) {
    animation_frames_->RequestPostLifecycleSteps(std::move(steps));
  }
}

bool Window::HasHadTimeForFrame() const {
  return animation_frames_ && animation_frames_->HasHadTimeForFrame();
}

bool Window::HasHadFrameSince(const AnimationClock::Moment& moment) const {
  return animation_frames_ && animation_frames_->HasHadFrameSince(moment);
}

bool Window::HasBegunFrameSince(const AnimationClock::Moment& moment) const {
  return animation_frames_ && animation_frames_->HasBegunFrameSince(moment);
}

bool Window::HasHadTimeForFrameSinceStyleChange() const {
  return animation_frames_ &&
         animation_frames_->HasHadTimeForFrameSinceStyleChange();
}

bool Window::MayHaveHadFrameSince(const StyleChangeTask& change) const {
  return animation_frames_ && animation_frames_->MayHaveHadFrameSince(change);
}

bool Window::HadFrameSinceStyleChange() const {
  return animation_frames_ && animation_frames_->HadFrameSinceStyleChange();
}

std::optional<uint64_t> Window::StyleChangeCountAfterFrame() const {
  return animation_frames_ ? animation_frames_->StyleChangeCountAfterFrame()
                           : std::nullopt;
}

size_t Window::AnimationFrameCallbackCount() const {
  return animation_frames_ ? animation_frames_->size() : 0;
}

bool Window::AnimationsNeedFrame() const {
  if (!animation_frames_) {
    return false;
  }
  const DocumentAnimations* const animations =
      GetDocument().GetDocumentAnimationsIfExists();
  return animation_frames_->AnimationsNeedFrame() ||
         GetDocument().WaitsForLayoutInFrame(LayoutReason::kAnimations) ||
         (animations && animations->WaitsToWake());
}

void Window::EnqueueAnimationFrameEvent(EventTarget& target,
                                        mitto::Event& event) {
  if (animation_frames_) {
    animation_frames_->EnqueueEvent(target, event);
  }
}

void Window::EnqueuePerFrameEvent(EventTarget& target, mitto::Event& event) {
  if (animation_frames_) {
    animation_frames_->EnqueuePerFrameEvent(target, event);
  }
}

void Window::EnqueueAnimationFrameTask(base::OnceClosure task) {
  if (animation_frames_) {
    animation_frames_->EnqueueTask(std::move(task));
  }
}

void Window::SetHasAutofocusCandidates(bool has) {
  if (animation_frames_) {
    animation_frames_->SetHasAutofocusCandidates(has);
  }
}

void Window::DeferLifecycleUpdates() {
  if (animation_frames_) {
    animation_frames_->DeferLifecycleUpdates();
  }
}

void Window::BeginLifecycleUpdates() {
  if (animation_frames_) {
    animation_frames_->BeginLifecycleUpdates();
  }
}

bool Window::LifecycleUpdatesDeferred() const {
  return animation_frames_ && animation_frames_->LifecycleUpdatesDeferred();
}

size_t Window::ScheduledTaskCount() const {
  return scheduler_ ? scheduler_->pending_tasks() : 0;
}

// LocalDOMWindow::event(): the current event, or undefined.
v8::Local<v8::Value> Window::Event() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!current_event_) {
    return v8::Undefined(isolate);
  }
  return current_event_->ToV8(isolate);
}

uint32_t Window::Length() const {
  return frame_ ? static_cast<uint32_t>(frame_->ScopedChildCount()) : 0;
}

// DOMWindow::top(): the window of the frame's top-level frame. A window without
// a frame has none, unless it is the Page program's own, which runs a script
// with no frames and is a top-level window.
Window* Window::Top() {
  if (!frame_) {
    return HasContext() ? this : nullptr;
  }
  return frame_->Top().DomWindow();
}

// DOMWindow::parent(): the window of the frame's parent, or the frame's own
// for a top-level frame.
Window* Window::Parent() {
  if (!frame_) {
    return HasContext() ? this : nullptr;
  }
  mitto::Frame* const parent = frame_->Parent();
  return parent ? parent->DomWindow() : frame_->DomWindow();
}

void Window::Stop() {
  if (!frame_) {
    return;
  }
  if (NavigationClient* const client = GetNavigationClient()) {
    client->StopAllLoaders(/*reopens=*/false);
  }
}

// Upstream: third_party/blink/renderer/core/frame/dom_window.cc
void Window::Focus() {
  if (frame_) {
    frame_->GetFocusController().FocusDocumentView(frame_);
  }
}

void Window::Close() {
  // Only a top-level window, which the incumbent window's document, while its
  // frame shows it, may navigate.
  if (!frame_ || frame_->Parent()) {
    return;
  }
  Window* const incumbent = Incumbent();
  if (!incumbent || !incumbent->HasDocument() || !incumbent->GetFrame() ||
      !CanNavigate(*incumbent->GetFrame(), *frame_, GURL())) {
    return;
  }
  // The HTML Standard's script-closable: a window that a script opened, or
  // one whose session history holds one entry.
  const NavigationClient* const client = GetNavigationClient();
  if (!frame_->OpenedByDom() && client &&
      client->GetHistoryCounts().length > 1) {
    incumbent->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "Scripts may close only the windows that were opened by them.");
    return;
  }
  if (!frame_->MayCloseWindow()) {
    return;
  }
  // LocalFrame::ShouldClose(): its documents' beforeunload listeners, which
  // keep no window open here (Document::DispatchBeforeUnloadEvent()), but for
  // one that takes its frame away.
  if (!DispatchBeforeUnloadEvents(*this) || !frame_) {
    return;
  }
  frame_->CloseSoon();
  window_is_closing_ = true;
}

Window* Window::AnonymousIndexedGetter(uint32_t index) {
  Frame* const child = frame_ ? frame_->ScopedChild(size_t{index}) : nullptr;
  return child ? child->DomWindow() : nullptr;
}

Element* Window::FrameElement() const {
  HTMLFrameOwnerElement* const owner = frame_ ? frame_->Owner() : nullptr;
  if (!owner) {
    return nullptr;
  }
  // [CheckSecurity=ReturnValue]: the element only for a caller that may access
  // its document's window.
  const Window* const parent_window = frame_->Parent()->DomWindow();
  if (!parent_window || !CanAccess(Window::Current(), *parent_window)) {
    return nullptr;
  }
  return owner;
}

std::u16string Window::Name() const {
  if (frame_) {
    return frame_->Name();
  }
  return HasContext() ? frameless_name_ : std::u16string();
}

void Window::SetName(const std::u16string& name) {
  if (frame_) {
    frame_->SetName(name);
  } else if (HasContext()) {
    // The Page program's own window, a top-level one with no frame, keeps it.
    frameless_name_ = name;
  }
}

v8::Local<v8::Value> Window::OpenerForBindings() const {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  mitto::Frame* const opener = frame_ ? frame_->Opener() : nullptr;
  return opener ? opener->DomWindow()->ToV8(isolate)
                : v8::Local<v8::Value>(v8::Null(isolate));
}

// DOMWindow::setOpenerForBindings(): any value shadows the attribute with a
// data property of the window, and null disowns the opener.
void Window::SetOpenerForBindings(v8::Local<v8::Value> opener,
                                  bindings::ExceptionState& exception_state) {
  if (!HasContext()) {
    return;
  }
  if (opener->IsNull() && frame_) {
    frame_->SetOpener(nullptr);
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  v8::PropertyDescriptor descriptor(opener, /*writable=*/true);
  descriptor.set_enumerable(true);
  descriptor.set_configurable(true);
  bool defined = false;
  if (ToV8(isolate)
          ->DefineProperty(isolate->GetCurrentContext(),
                           v8::String::NewFromUtf8Literal(isolate, "opener"),
                           descriptor)
          .To(&defined) &&
      !defined) {
    exception_state.ThrowTypeError("Cannot redefine the property.");
  }
}

// The serialized origin of the window's document, "null" for an opaque one, as
// LocalDOMWindow::origin() gives it.
std::u16string Window::Origin() const {
  return base::UTF8ToUTF16(document_->GetOrigin().Serialize());
}

bool Window::IsSecureContextForBindings() const {
  return IsSecureContext();
}

bool Window::Credentialless() const {
  return GetDocument().IsCredentialless();
}

CrashReportContext* Window::CrashReport() {
  if (!crash_report_) {
    crash_report_ = CrashReportContext::Create();
  }
  return crash_report_.Get();
}

mitto::Location* Window::Location() {
  if (!location_) {
    location_ = Location::Create(this);
  }
  return location_.Get();
}

uint64_t Window::ScheduleFormSubmission(WindowTasks* tasks,
                                        base::OnceClosure navigate) {
  const uint64_t number = ++last_form_submission_;
  planned_form_submission_ = number;
  if (tasks) {
    tasks->PostTask(
        TaskType::kDOMManipulation,
        base::BindOnce(
            [](const cppgc::WeakPersistent<Window>& window, uint64_t number,
               base::OnceClosure navigate) {
              if (!window || window->planned_form_submission_ != number) {
                return;
              }
              window->planned_form_submission_ = 0;
              std::move(navigate).Run();
            },
            cppgc::WeakPersistent<Window>(this), number, std::move(navigate)));
  }
  return number;
}

void Window::SetCurrentHistoryItem(const HistoryItem& item) {
  current_history_item_ = std::make_unique<HistoryItem>(item);
}

mitto::History* Window::History() {
  if (!history_) {
    history_ = History::Create(this);
  }
  return history_.Get();
}

BarProp* Window::Bar(BarKind kind) {
  if (!bars_[kind]) {
    bars_[kind] = BarProp::Create(*this);
  }
  return bars_[kind].Get();
}

mitto::VisualViewport* Window::VisualViewport() {
  if (!visual_viewport_) {
    visual_viewport_ = VisualViewport::Create(this);
  }
  return visual_viewport_.Get();
}

ResizeObserverController& Window::EnsureResizeObserverController() {
  if (!resize_observer_controller_) {
    resize_observer_controller_ =
        bindings::MakeGarbageCollected<ResizeObserverController>();
  }
  return *resize_observer_controller_;
}

IntersectionObserverController& Window::EnsureIntersectionObserverController() {
  if (!intersection_observer_controller_) {
    intersection_observer_controller_ =
        bindings::MakeGarbageCollected<IntersectionObserverController>(*this);
  }
  return *intersection_observer_controller_;
}

mitto::Viewport* Window::Viewport() {
  if (!viewport_) {
    viewport_ = Viewport::Create(Start(), this);
  }
  return viewport_.Get();
}

mitto::StyleMedia* Window::StyleMedia() {
  if (!style_media_) {
    style_media_ = StyleMedia::Create();
  }
  return style_media_.Get();
}

mitto::Navigation* Window::Navigation() {
  if (!navigation_) {
    navigation_ = Navigation::Create(this);
  }
  return navigation_.Get();
}

Modulator* Window::GetModulator() {
  if (!modulator_) {
    modulator_ = bindings::MakeGarbageCollected<Modulator>(*this);
  }
  return modulator_.Get();
}

mitto::Crypto* Window::Crypto() {
  if (!crypto_) {
    crypto_ = mitto::Crypto::Create();
  }
  return crypto_.Get();
}

// GlobalCookieStore::cookieStore(): the window's supplement.
mitto::CookieStore* Window::CookieStore() {
  if (!cookie_store_) {
    cookie_store_ = bindings::MakeGarbageCollected<mitto::CookieStore>(this);
  }
  return cookie_store_.Get();
}

// SpeechSynthesis::speechSynthesis(): the window's supplement.
mitto::SpeechSynthesis* Window::SpeechSynthesis() {
  if (!speech_synthesis_) {
    speech_synthesis_ =
        bindings::MakeGarbageCollected<mitto::SpeechSynthesis>(this);
  }
  return speech_synthesis_.Get();
}

TrustedTypePolicyFactory* Window::TrustedTypes() {
  if (!trusted_types_) {
    trusted_types_ =
        bindings::MakeGarbageCollected<TrustedTypePolicyFactory>(*this);
  }
  return trusted_types_.Get();
}

mitto::CacheStorage* Window::Caches(bindings::ExceptionState& exception_state) {
  // GlobalCacheStorage::CanCreateCacheStorage(): a document whose origin is
  // opaque, as one that the Session did not load over HTTP or HTTPS has, may
  // not.
  if (!GetDocument().GetCacheStorageHost()) {
    exception_state.ThrowDOMException(
        "SecurityError",
        GetDocument().IsSandboxed(SandboxFlags::kOrigin)
            ? "Cache storage is disabled because the context is sandboxed and "
              "lacks the 'allow-same-origin' flag."
            : "Access to cache storage is denied.");
    return nullptr;
  }
  if (!caches_) {
    caches_ = bindings::MakeGarbageCollected<mitto::CacheStorage>(this);
  }
  return caches_.Get();
}

FetchLaterResult* Window::FetchLater(
    const bindings::RequestOrUSVString& input,
    const bindings::DeferredRequestInit& init,
    bindings::ExceptionState& exception_state) {
  // In this window's realm, as Blink's bindings give a non-static operation
  // its receiver's ScriptState, so that a fetchLater() that another window
  // borrows resolves, queues and goes as this one's.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> context;
  if (HasContext() &&
      ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context)) {
    const v8::Context::Scope context_scope(context);
    return mitto::FetchLater(*this, input, init, exception_state);
  }
  return mitto::FetchLater(*this, input, init, exception_state);
}

const scoped_refptr<DeferredFetches>& Window::GetDeferredFetches() {
  if (!deferred_fetches_) {
    deferred_fetches_ = base::MakeRefCounted<DeferredFetches>();
  }
  return deferred_fetches_;
}

IDBFactory* Window::IndexedDB() {
  if (!indexed_db_) {
    indexed_db_ = bindings::MakeGarbageCollected<IDBFactory>(this);
  }
  return indexed_db_.Get();
}

// DOMScheduler::scheduler(): the window's supplement.
mitto::Scheduler* Window::Scheduler() {
  if (!scheduler_) {
    scheduler_ = bindings::MakeGarbageCollected<mitto::Scheduler>(this);
  }
  return scheduler_.Get();
}

CustomElementRegistry* Window::CustomElements() {
  if (!custom_elements_) {
    custom_elements_ = CustomElementRegistry::Create(*this);
  }
  return custom_elements_.Get();
}

HighlightRegistry* Window::Highlights() {
  if (!highlights_) {
    highlights_ = bindings::MakeGarbageCollected<HighlightRegistry>(*this);
  }
  return highlights_.Get();
}

CloseWatcherStack& Window::GetCloseWatcherStack() {
  if (!close_watcher_stack_) {
    close_watcher_stack_ =
        bindings::MakeGarbageCollected<CloseWatcherStack>(*this);
  }
  return *close_watcher_stack_;
}

InputDeviceCapabilitiesConstants* Window::GetInputDeviceCapabilities() {
  if (!input_capabilities_) {
    input_capabilities_ =
        bindings::MakeGarbageCollected<InputDeviceCapabilitiesConstants>();
  }
  return input_capabilities_.Get();
}

mitto::PaintWorklet* Window::PaintWorklet() {
  if (!paint_worklet_ && HasContext()) {
    paint_worklet_ = bindings::MakeGarbageCollected<mitto::PaintWorklet>(*this);
  }
  return paint_worklet_.Get();
}

mitto::Navigator* Window::Navigator() {
  if (!navigator_) {
    navigator_ = mitto::Navigator::Create(Start(), Connection(), this);
  }
  return navigator_.Get();
}

mitto::Screen* Window::Screen() {
  if (!screen_) {
    screen_ = mitto::Screen::Create(Start(), *this);
  }
  return screen_.Get();
}

// As Blink's LocalDOMWindow::matchMedia().
MediaQueryList* Window::MatchMedia(const std::u16string& query) {
  return MediaQueryList::Create(this, query);
}

CSSStyleDeclaration* Window::GetComputedStyle(
    Element* element,
    const std::optional<std::optional<std::u16string>>& pseudo_element) {
  return bindings::MakeGarbageCollected<CSSComputedStyleDeclaration>(
      *element,
      pseudo_element.value_or(std::nullopt).value_or(std::u16string()));
}

CacheStorageHost* Window::GetCacheStorageHost() const {
  return GetDocument().GetCacheStorageHost();
}

IndexedDbHost* Window::GetIndexedDbHost() const {
  return GetDocument().GetIndexedDbHost();
}

StorageBucketHost* Window::GetStorageBucketHost() const {
  return GetDocument().GetStorageBucketHost();
}

bool Window::HasPublicKeyRequest() const {
  return navigator_ && navigator_->HasPublicKeyRequest();
}

mitto::LockManager* Window::GetLockManagerIfExists() const {
  return navigator_ ? navigator_->GetLocksIfExists() : nullptr;
}

mitto::Selection* Window::GetSelection() const {
  if (!frame_ || !document_) {
    return nullptr;
  }
  return document_->GetSelection();
}

void Window::RequestResize(bindings::ExceptionState& exception_state) {
  if (document_) {
    document_->RequestResizeResponsiveIframe(exception_state);
  }
}

mitto::Performance* Window::Performance() {
  if (!performance_) {
    performance_ =
        Performance::Create(*this, TimeOrigin(), &GetDocumentLoadTiming(),
                            CrossOriginIsolatedCapability());
  }
  return performance_.Get();
}

void Window::SetDocumentLoadTiming(DocumentLoadTiming* timing) {
  document_load_timing_ = timing;
  if (timing) {
    timing->cross_origin_isolated_capability = CrossOriginIsolatedCapability();
  }
}

DocumentLoadTiming& Window::GetDocumentLoadTiming() {
  if (!document_load_timing_) {
    document_load_timing_ =
        bindings::MakeGarbageCollected<DocumentLoadTiming>(TimeOrigin());
  }
  return *document_load_timing_;
}

Window* Window::ToWindow() {
  return this;
}

bool Window::IsWindow() const {
  return true;
}

FetchReferrerPolicy Window::GetReferrerPolicy() const {
  return GetDocument().GetReferrerPolicy();
}

TrustedTypePolicyFactory* Window::GetTrustedTypes() {
  return TrustedTypes();
}

ContentSecurityPolicy* Window::GetContentSecurityPolicy() {
  return GetDocument().GetContentSecurityPolicy();
}

std::u16string Window::Url() const {
  return GetDocument().UrlForBinding();
}

EventTarget* Window::ErrorEventTarget() {
  return this;
}

url::Origin Window::GetSecurityOrigin() const {
  return GetDocument().GetOrigin();
}

void Window::AddPolicyMessage(ConsoleLevel level,
                              std::string text,
                              bool discard_duplicate) {
  if (frame_ && frame_->Top().AddPolicyMessage(text, discard_duplicate)) {
    AddConsoleMessage(level, std::move(text));
  }
}

RendererProcess Window::Process() const {
  if (process_) {
    return *process_;
  }
  return {GetSecurityOrigin(),
          HasDocument() && GetDocument().IsInSandboxedProcess(),
          IsolatedByDocumentPolicy(), in_origin_keyed_process_};
}

bool Window::IsInFrame() const {
  return frame_ && frame_->Parent();
}

int32_t Window::InnerWidth() {
  return GetViewportSize().width();
}

int32_t Window::InnerHeight() {
  return GetViewportSize().height();
}

double Window::DevicePixelRatio() {
  if (HTMLFrameOwnerElement* const owner = frame_ ? frame_->Owner() : nullptr) {
    owner->UpdateFrameZoom();
  }
  return LayoutZoomFactor();
}

float Window::LayoutZoomFactor() const {
  const HTMLFrameOwnerElement* const owner = frame_ ? frame_->Owner() : nullptr;
  return owner ? owner->FrameZoom() : static_cast<float>(Start().scale);
}

gfx::Size Window::GetViewportSize() {
  if (!IsInFrame()) {
    return gfx::Size(Start().viewport_width, Start().viewport_height);
  }
  // Blink passes the zoom to AdjustInt() along with the size, for which it lays
  // out. Which of the two comes first is up to the compiler: Chrome on Windows
  // still reads the old zoom.
  HTMLFrameOwnerElement* const owner = frame_->Owner();
  if (owner) {
    owner->UpdateFrameZoom();
  }
  const float zoom = LayoutZoomFactor();
  if (owner) {
    owner->GetDocument().UpdateStyleAndLayoutInAnyFrame();
  }
  const gfx::Size size = layout_size_.value_or(gfx::Size());
  return gfx::Size(AdjustForAbsoluteZoom::AdjustInt(size.width(), zoom),
                   AdjustForAbsoluteZoom::AdjustInt(size.height(), zoom));
}

gfx::SizeF Window::ViewportSize() const {
  DCHECK(IsInFrame());
  return gfx::ScaleSize(gfx::SizeF(layout_size_.value_or(gfx::Size())),
                        1 / LayoutZoomFactor());
}

bool Window::IsViewportSizeOutdated() const {
  const mitto::Frame* const parent = frame_ ? frame_->Parent() : nullptr;
  const Window* const parent_window = parent ? parent->DomWindow() : nullptr;
  const HTMLFrameOwnerElement* const owner = frame_ ? frame_->Owner() : nullptr;
  // A layout around an SVG document may bring that document's own style up to
  // date, which what asks here may be in the middle of changing.
  if (!parent_window || !owner || !HasDocument() ||
      is_taking_initial_layout_size_ || GetDocument().IsSVGDocument()) {
    return false;
  }
  return HasLayoutSize()
             ? parent_window->HasHadFrameSince(
                   owner->GetDocument().LastLayout())
             : HasHadFirstLayoutSizeInBlink() ||
                   // Document::DispatchLoadEventAndFinalize()
                   (GetDocument().LoadEventFinished() &&
                    !GetDocument().IsInitialOrSynchronousAboutBlank());
}

void Window::UpdateViewportSize() {
  if (IsViewportSizeOutdated()) {
    // What has changed since that frame counts already.
    frame_->Owner()->GetDocument().UpdateStyleAndLayout();
  }
}

void Window::EnqueueResizeEvents() {
  const auto enqueue = [this](EventTarget& target) {
    mitto::Event* const event =
        mitto::Event::Create(u"resize", bindings::EventInit());
    event->SetTrusted(true);
    EnqueuePerFrameEvent(target, *event);
  };
  enqueue(*this);
  // Blink's windows have theirs from the start, so one that a script reads
  // before the event fires hears of it too.
  enqueue(*VisualViewport());
}

void Window::SetLayoutSize(const gfx::Size& size) {
  if (is_taking_initial_layout_size_) {
    return;
  }
  const gfx::Size size_of_styles = layout_size_.value_or(gfx::Size());
  std::optional<gfx::Size> old_size = std::exchange(layout_size_, size);
  if (std::exchange(is_layout_size_provisional_, false)) {
    old_size.reset();
  }
  const bool is_resized = old_size.value_or(gfx::Size()) != size;
  if ((!is_resized && size_of_styles == size) || !HasDocument()) {
    return;
  }
  using ViewportChange = mitto::Document::ViewportChange;
  ViewportChange change = ViewportChange::kSize;
  if (!is_resized) {
    // Only the styles have seen the provisional size.
    change = ViewportChange::kLateFirstSize;
  } else if (!old_size) {
    change = !awaits_first_layout_size_ && HasHadFirstLayoutSizeInBlink()
                 ? ViewportChange::kLateFirstSize
                 : ViewportChange::kFirstSize;
  }
  GetDocument().LayoutViewportWasResized(change);
}

void Window::SetProvisionalLayoutSize(const gfx::Size& size) {
  layout_size_ = size;
  is_layout_size_provisional_ = true;
  // Without `resize`.
  GetDocument().LayoutViewportWasResized(
      mitto::Document::ViewportChange::kLateFirstSize);
}

void Window::TakeInitialLayoutSize(HTMLFrameOwnerElement& owner,
                                   bool lays_out,
                                   bool is_known_in_blink) {
  layout_size_.reset();
  is_layout_size_provisional_ = false;
  if (lays_out) {
    const base::AutoReset<bool> is_taking(&is_taking_initial_layout_size_,
                                          true);
    owner.GetDocument().UpdateStyleAndLayout();
  }
  layout_size_ = owner.LaidOutFrameSize();
  // Of the last document, if this one has taken the window over.
  awaits_first_layout_size_ = false;
  is_first_layout_size_known_in_blink_ = is_known_in_blink;
  document_came_ = AnimationClock::CurrentMoment();
}

bool Window::HasHadFirstLayoutSizeInBlink() const {
  const mitto::Frame* const parent = frame_ ? frame_->Parent() : nullptr;
  const Window* const parent_window = parent ? parent->DomWindow() : nullptr;
  if (is_first_layout_size_known_in_blink_ || !parent_window) {
    return is_first_layout_size_known_in_blink_;
  }
  // A document that has loaded is laid out by then, any other one only at the
  // end of the frame.
  return HasDocument() && !frame_->IsLoading() &&
                 GetDocument().GetReadiness() ==
                     mitto::Document::Readiness::kComplete
             ? parent_window->HasBegunFrameSince(document_came_)
             : parent_window->HasHadFrameSince(document_came_);
}

void Window::AwaitFirstLayoutSize() {
  if (!IsInFrame() || !HasDocument() || HasLayoutSize() ||
      awaits_first_layout_size_ || HasHadFirstLayoutSizeInBlink()) {
    return;
  }
  awaits_first_layout_size_ = true;
  // Document::DispatchLoadEventAndFinalize() lays out what has loaded. Chrome
  // does it for an initial empty document too, in a task soon after its
  // element came, which Blink's own code does not ask for. It sees what has
  // changed since a script read the size. An element that loads something else
  // has no such task.
  WindowTasks* const tasks = GetTasks();
  if (!tasks || frame_->IsLoading() ||
      GetDocument().GetReadiness() != mitto::Document::Readiness::kComplete) {
    return;
  }
  tasks->PostTask(
      TaskType::kInternalDefault,
      base::BindOnce(
          [](const cppgc::WeakPersistent<mitto::Document>& document) {
            if (document && document->IsCurrentDocumentOfItsWindow()) {
              document->UpdateStyleAndLayout();
            }
          },
          cppgc::WeakPersistent<mitto::Document>(document_.Get())));
}

bool Window::AllowsLocalNetwork(network::IPAddressSpace space) {
  return GetDocument().IsFeatureEnabled(space == network::IPAddressSpace::kLocal
                                            ? "local-network"
                                            : "loopback-network");
}

bool Window::AllowsHighEntropyValues() {
  return GetDocument().IsFeatureEnabledOrReport(
      "ch-ua-high-entropy-values",
      "Collection of high-entropy user-agent client hints is disabled for this "
      "document.");
}

bool Window::AllowsEncryptedMedia() {
  return GetDocument().IsFeatureEnabledOrReport("encrypted-media");
}

size_t Window::OriginChangesToTop() const {
  size_t changes = 0;
  url::Origin origin = GetSecurityOrigin();
  for (mitto::Frame* frame = frame_ ? frame_->Parent() : nullptr; frame;
       frame = frame->Parent()) {
    const url::Origin parent = frame->DomWindow()->GetSecurityOrigin();
    if (!origin.IsSameOriginWith(parent)) {
      ++changes;
      origin = parent;
    }
  }
  return changes;
}

bool Window::IsCrossOriginToTop() const {
  return frame_ && !GetSecurityOrigin().IsSameOriginWith(
                       frame_->Top().DomWindow()->GetSecurityOrigin());
}

bool Window::CanAccessTop() const {
  return !frame_ || CanAccessFrame(*this, *frame_->Top().DomWindow());
}

bool Window::CanExecuteScripts(bool about_to_execute) {
  if (!HasDocument() || !GetDocument().IsSandboxed(SandboxFlags::kScripts)) {
    return true;
  }
  if (about_to_execute) {
    AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Blocked script execution in '",
                      ElidedUrl(GURL(GetDocument().UrlForBinding())),
                      "' because the document's frame is sandboxed and the "
                      "'allow-scripts' permission is not set."}));
  }
  return false;
}

url::Origin Window::AgentClusterOrigin() const {
  return GetSecurityOrigin();
}

std::string Window::StorageKey() const {
  std::vector<url::Origin> ancestors;
  const Window* top = this;
  for (const mitto::Frame* ancestor = frame_ ? frame_->Parent() : nullptr;
       ancestor; ancestor = ancestor->Parent()) {
    if (const Window* const window = ancestor->DomWindow()) {
      ancestors.push_back(window->GetSecurityOrigin());
      top = window;
    }
  }
  // A credentialless document's has the nonce of its top-level document's
  // credentialless frames, as the Session keys its storage.
  if (GetDocument().InCredentiallessPartition() && top != this) {
    return SerializeStorageKeyWithNonce(
        GetSecurityOrigin(), top->GetDocument().CredentiallessNonce());
  }
  return SerializeStorageKey(GetSecurityOrigin(), ancestors);
}

GURL Window::CompleteUrl(std::u16string_view url) const {
  return GetDocument().CompleteUrl(url);
}

GURL Window::BaseUrl() const {
  return GetDocument().BaseUrl();
}

size_t Window::TimerCount() const {
  return ExecutionContext::TimerCount() +
         (navigator_ ? navigator_->GeolocationTimerCount() : 0);
}

// Upstream: third_party/blink/renderer/modules/filesystem/dom_window_file_system.cc
// Upstream: third_party/blink/renderer/modules/filesystem/file_system_callbacks.cc
// Upstream: third_party/blink/renderer/core/fileapi/file_error.cc
void Window::WebkitRequestFileSystem(uint16_t type,
                                     int64_t size,
                                     v8::Local<v8::Object> success_callback,
                                     v8::Local<v8::Object> error_callback) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  // DOMFileSystem::ReportError(): the error callback, if any, from a task of
  // its own, with the DOMException of FileError's code and message.
  const auto report_error = [&](std::string name, std::string message) {
    if (error_callback.IsEmpty()) {
      return;
    }
    CallCallbackInterfaceFromTask(
        isolate, error_callback, "ErrorCallback",
        base::BindOnce(
            [](const std::string& name, const std::string& message,
               v8::Isolate* isolate) {
              return bindings::PerIsolateData::From(isolate)
                  ->dom_exception_hooks()
                  .create(isolate, name, message);
            },
            std::move(name), std::move(message)));
  };
  // SecurityOrigin::CanAccessFileSystem().
  const url::Origin origin = GetSecurityOrigin();
  if (origin.opaque()) {
    report_error("SecurityError",
                 "It was determined that certain files are unsafe for access "
                 "within a Web application, or that too many calls are being "
                 "made on file resources.");
    return;
  }
  if (type != static_cast<uint16_t>(DOMFileSystem::Type::kTemporary) &&
      type != static_cast<uint16_t>(DOMFileSystem::Type::kPersistent)) {
    report_error("InvalidModificationError",
                 "The object can not be modified in this way.");
    return;
  }
  // The browser opens the origin's file system whatever size the page asks
  // for, and FileSystemCallbacks makes its DOMFileSystem.
  CallCallbackInterfaceFromTask(
      isolate, success_callback, "FileSystemCallback",
      base::BindOnce(
          [](const url::Origin& origin, DOMFileSystem::Type type,
             v8::Isolate* isolate) -> v8::Local<v8::Value> {
            return DOMFileSystem::Create(origin, type)->ToV8(isolate);
          },
          origin, static_cast<DOMFileSystem::Type>(type)));
}

void Window::SetAnimationFrames(AnimationFrameController* animation_frames) {
  animation_frames_ = animation_frames;
  FrameScrolling* const frame_scrolling =
      document_ ? document_->ExistingFrameScrolling() : nullptr;
  if (!animation_frames && frame_scrolling) {
    frame_scrolling->CancelScrollAnimations();
  }
}

void Window::SetDocument(mitto::Document* document) {
  if (document_) {
    document_->SetWindow(nullptr);
  }
  document_ = document;
  document_->SetWindow(this);
  // The document's Content-Security-Policies are the window's, whose console
  // hears what their parser found wrong, as Blink binds them in
  // DocumentLoader::InitializeWindow(), once the window has a console, which
  // PageFrame::AttachWindow() gives a new one.
  if (HasConsoleSink()) {
    document_->GetContentSecurityPolicy()->BindToDelegate(*this);
  }
  // LocalWindowProxy::UpdateDocumentWrapper(): the document's wrapper is
  // made in the window's context once it is the window's, so that it is of
  // the window's realm whichever context reaches it first.
  if (HasWrapper()) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    v8::Local<v8::Context> context;
    if (ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context)) {
      const v8::Context::Scope context_scope(context);
      std::ignore = document_->ToV8(isolate);
    }
  }
  // A document that elements gave named items before it was the window's,
  // such as the one the parser makes of a Page's markup, has their
  // properties now.
  AddNamedItemProperties(*document_);
}

v8::MaybeLocal<v8::Context> Window::ContextOfGlobalProxy(v8::Isolate* isolate) {
  v8::Local<v8::Context> context;
  if (!ToV8(isolate)->GetCreationContext(isolate).ToLocal(&context) ||
      From(isolate, context) != this) {
    return v8::MaybeLocal<v8::Context>();
  }
  return context;
}

void Window::AssociateWithContext(v8::Isolate* isolate,
                                  v8::Local<v8::Context> context) {
  AssociateWithGlobalProxy(isolate, context->Global());
  // LocalWindowProxy::SetupWindowPrototypeChain():
  // [CachedAccessor=kWindowProxy] reads the global proxy from itself.
  std::ignore = context->Global()->SetPrivate(
      context, bindings::WindowProxyCachedAccessor(isolate), context->Global());
}

}  // namespace mitto
