// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2008, 2009, 2011 Google Inc. All rights reserved.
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
// The HTML Standard's Window, a Page's global object, with `window`, `self`,
// `document`, `performance`, animation frame callbacks, fetch(), `navigator`,
// `screen` and `crypto`, and the window's place and size as the Session's
// Machine has them, beside what every ExecutionContext has, the timers,
// queueMicrotask(), atob() and btoa(); its other members are Known Gaps.
//
// A context's global object and its global proxy both wrap the Window, as in
// Blink, so that a call whose receiver is either finds it. The window's
// wrapper is the global proxy, which `window`, `self` and globalThis are.
//
// Upstream: third_party/blink/renderer/core/frame/dom_window.h
// Upstream: third_party/blink/renderer/core/frame/local_dom_window.h
// Upstream: third_party/blink/renderer/bindings/core/v8/local_window_proxy.cc
// Upstream: third_party/blink/renderer/modules/crypto/global_crypto.cc

#ifndef MITTO_DOM_WINDOW_H_
#define MITTO_DOM_WINDOW_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "build/build_config.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/animation/animation_clock.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/window_properties.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_f.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

#if BUILDFLAG(IS_WIN)
// base/win/windows_types.h defines PostMessage as PostMessageW, as <windows.h>
// does, which would rename the member wherever it came first. Once its guard
// has seen it, the name stays the member's.
#include "base/win/windows_types.h"
#undef PostMessage
#endif  // BUILDFLAG(IS_WIN)

namespace mitto {

class AnimationFrameController;
class BarProp;
class CloseWatcherStack;
class CrashReportContext;
struct HistoryItem;
struct StyleChangeTask;
class CacheStorage;
class CacheStorageHost;
class IndexedDbHost;
class IntersectionObserverController;
class StorageBucketHost;
class CookieStore;
class Storage;
class Crypto;
class CSSStyleDeclaration;
class CustomElementRegistry;
class DeferredFetches;
class Document;
class DocumentLoadTiming;
class Element;
class Event;
class FetchLaterResult;
class Frame;
class HTMLFrameOwnerElement;
class HighlightRegistry;
class History;
class IDBFactory;
class IdleTaskController;
class InputDeviceCapabilitiesConstants;
class Location;
class LockManager;
class MediaQueryList;
class Modulator;
class Navigation;
class NavigationClient;
class Navigator;
class PaintWorklet;
class Performance;
class ResizeObserverController;
class Scheduler;
class Screen;
class Selection;
class SpeechSynthesis;
class StyleMedia;
class TrustedTypePolicyFactory;
class Viewport;
class VisualViewport;
class WorkletScopeFactory;

class Window final : public WindowProperties, public ExecutionContext {
 public:
  static Window* Create();
  // The Window of the isolate's current context.
  static Window& Current();
  // ExecutionContext::OfReceiver(), of a member that windows alone have.
  static Window& OfReceiver();
  // The window of `context`, as ExecutionContext::From() finds it, or null
  // for a context of none or of a worker.
  static Window* From(v8::Isolate* isolate, v8::Local<v8::Context> context);
  // The windows of the entered and the incumbent contexts, as Blink's
  // EnteredDOMWindow() and IncumbentDOMWindow() give them: the window whose
  // script the task entered, and the one whose script made the call. Null
  // outside a context.
  static Window* Entered();
  static Window* Incumbent();
  // Whether `accessing_context` may access the window that `accessed_object`,
  // a global proxy, gives, as bind_gen's AccessCheckCallback() of Window asks
  // BindingSecurity::ShouldAllowAccessTo(): for a window of the same origin and
  // agent cluster (CanAccess()). V8 asks for contexts of different security
  // tokens, such as that of a window that its frame navigated away from, which
  // loses its token.
  static bool AccessCheckCallback(v8::Local<v8::Context> accessing_context,
                                  v8::Local<v8::Object> accessed_object,
                                  v8::Local<v8::Value> data);
  // BindingSecurity::CanAccessWindow(): whether a script of `accessing` may
  // reach `target`, which needs its origin-domain and its agent cluster, as
  // SecurityOrigin::CanAccess() compares their agent cluster IDs, and Chrome
  // has a window of another one in another process. Its origin-domain is
  // its origin, or once document.domain set the domain of either, the
  // scheme and the domain, which both must have set alike.
  static bool CanAccess(const Window& accessing, const Window& target);
  // SecurityOrigin::CanAccess() of the origins of the frames of `accessing`
  // and `target`, which Blink asks of a frame that it may have only
  // replicated from another process, whose origin has no domain that
  // document.domain set (DomainSeenFrom()): the same origin where neither
  // set one, else CanAccess(). It sees both from the process of `viewer`,
  // whose script asks, or of `accessing` without one.
  static bool CanAccessFrame(const Window& accessing, const Window& target);
  static bool CanAccessFrame(const Window& accessing,
                             const Window& target,
                             const Window& viewer);
  // SecurityOrigin::CanAccess() of a SecurityOrigin that Blink makes for
  // `url`, which has no domain: of this window's origin, unless
  // document.domain set this window's.
  bool CanAccessOriginOf(const GURL& url) const;
  // The domain that document.domain set on this window's origin, as a script
  // of `accessing` sees it: none for a window in another process, whose
  // origin Blink has only replicated, or of no document yet.
  const std::string* DomainSeenFrom(const Window& accessing) const;
  // BindingSecurity::FailedAccessCheckFor(): throws the SecurityError that a
  // script of the current context gets for a property of the window that
  // `holder`, its global proxy, wraps, as the cross-origin interceptors throw
  // it (cross_origin_properties.h) and V8 through the isolate's failed access
  // check callback. A Page's windows have one WindowAgentFactory, so it is the
  // error of a "restricted" frame only where a window in the caller's process,
  // or the caller, has lost its frame.
  static void FailedAccessCheckFor(v8::Isolate* isolate,
                                   v8::Local<v8::Object> holder);
  // The same for `target`, as for the window of a Location that `holder` is.
  static void FailedAccessCheckFor(v8::Isolate* isolate, const Window& target);

  Window();
  ~Window() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  //
  // DOMWindow::window(), self() and frames(): the window of its frame, which
  // is itself, and none once it has lost its frame, as a removed frame's
  // window has, but for the Page program's window given a script, which has
  // none. A script that reads the property gets what the global proxy holds
  // ([CachedAccessor=kWindowProxy]); only a call of the getter comes here.
  Window* WindowForBinding() { return Self(); }
  Window* Self() { return frame_ || HasContext() ? this : nullptr; }
  mitto::Document* Document() const { return document_.Get(); }
  // getSelection(): its document's while its frame shows it, as Blink's
  // IsCurrentlyDisplayedInFrame() asks, and null otherwise.
  mitto::Selection* GetSelection() const;
  // Asks the element of the window's frame to take the size of the document,
  // Document::RequestResizeResponsiveIframe().
  void RequestResize(bindings::ExceptionState& exception_state);
  mitto::Performance* Performance() override;
  // The same, or null before the first call.
  mitto::Performance* ExistingPerformance() const { return performance_.Get(); }
  // The document's.
  CacheStorageHost* GetCacheStorageHost() const override;
  IndexedDbHost* GetIndexedDbHost() const override;
  StorageBucketHost* GetStorageBucketHost() const override;
  // DOMWindowFileSystem's: the file system of the document's origin, from a
  // task of its own, as Chrome's browser opens one for a new profile, or an
  // error for an opaque origin or a type other than TEMPORARY and PERSISTENT.
  void WebkitRequestFileSystem(uint16_t type,
                               int64_t size,
                               v8::Local<v8::Object> success_callback,
                               v8::Local<v8::Object> error_callback);
  mitto::Navigator* Navigator();
  // Whether the browser holds a WebAuthn request of the window's document.
  bool HasPublicKeyRequest() const;
  // The window's Web Locks, if a script has reached them.
  mitto::LockManager* GetLockManagerIfExists() const;
  mitto::Navigator* ClientInformation() { return Navigator(); }
  mitto::Screen* Screen();
  // The size of the viewport, once the box of a frame's element is laid out.
  int32_t InnerWidth();
  int32_t InnerHeight();
  int32_t ScreenX() const { return Start().window_x; }
  int32_t ScreenLeft() const { return ScreenX(); }
  int32_t ScreenY() const { return Start().window_y; }
  int32_t ScreenTop() const { return ScreenY(); }
  int32_t OuterWidth() const { return Start().window_width; }
  int32_t OuterHeight() const { return Start().window_height; }
  double DevicePixelRatio();
  MediaQueryList* MatchMedia(const std::u16string& query);
  CSSStyleDeclaration* GetComputedStyle(
      Element* element,
      const std::optional<std::optional<std::u16string>>& pseudo_element);
  // The window's place in its frame's tree, as Blink's DOMWindow gives it:
  // itself for frames, its top-level frame's window, its parent frame's, or
  // its own for a top-level window, which has no opener. A window that has
  // lost its frame, as one whose document a navigation replaced, has neither
  // frames, top nor parent, and no children. The Page program given a script
  // has no frame, and its window is a top-level one.
  Window* Frames() { return Self(); }
  uint32_t Length() const;
  Window* Top();
  Window* Parent();
  // DOMWindow::AnonymousIndexedGetter(): window[index], the window of the
  // frame's child of that index, in the order the children were made.
  Window* AnonymousIndexedGetter(uint32_t index);
  // LocalDOMWindow::frameElement(): the element that holds the window's frame
  // in its parent's document, or null for a top-level window, and for a caller
  // of another origin than that document, as [CheckSecurity=ReturnValue]
  // checks it.
  Element* FrameElement() const;
  // DOMWindow::CrossDocumentAccessPolicy: whether the two windows' frames are
  // of one WindowAgentFactory, which the messages below tell a "restricted"
  // frame by.
  enum class CrossDocumentAccessPolicy { kAllowed, kDisallowed };
  // DOMWindow::SanitizedCrossDomainAccessErrorMessage(): the message of the
  // SecurityError that a script of `accessing` gets for the window, which
  // names its own origin alone, or an empty one for a window that has lost its
  // frame, or for a caller whose document has no URL, which gets DOMException's
  // default.
  std::u16string SanitizedCrossDomainAccessErrorMessage(
      const Window* accessing,
      CrossDocumentAccessPolicy cross_document_access) const;
  // DOMWindow::CrossDomainAccessErrorMessage(): what the console says of that
  // error, which names both origins and why one may not reach the other, or
  // nothing where the one above is empty.
  std::u16string CrossDomainAccessErrorMessage(
      const Window* accessing,
      CrossDocumentAccessPolicy cross_document_access) const;
  // DOMWindow::closed(): whether close() has asked for the window's page to
  // close, or the window has lost its frame, as one whose frame went or whose
  // document a navigation replaced. The Page program's own window, which has
  // no frame, is open.
  bool Closed() const {
    return window_is_closing_ || (!frame_ && !HasContext());
  }
  // DOMWindow::Close(): a top-level window that the incumbent window's
  // document may navigate closes, if a script opened it or its history holds
  // one entry, else the console warns, once its documents' beforeunload
  // listeners let it, from a later task, and reads closed from now on. The
  // Page's own window does not close, a Known Gap.
  void Close();
  // DOMWindow::focus(): the window's frame takes the focus, as a script may
  // move it without a user's activation in Chrome. The page has the focus
  // always, and a top-level window does not come to the front, a Known Gap.
  void Focus();
  // DOMWindow::blur(), which does nothing in Chrome.
  void Blur() {}
  // LocalDOMWindow::stop(): the window's frame stops loading, as
  // FrameLoader::StopAllLoaders() has it with abort_client: its frames', its
  // document's parse and fetches, and the navigation that waits. A window
  // without a frame stops nothing.
  void Stop();
  // The name of the window's browsing context, which it keeps across its
  // documents, and which a window without a frame does not have.
  std::u16string Name() const;
  void SetName(const std::u16string& name);
  v8::Local<v8::Value> OpenerForBindings() const;
  void SetOpenerForBindings(v8::Local<v8::Value> opener,
                            bindings::ExceptionState& exception_state);
  std::u16string Origin() const override;
  bool IsSecureContextForBindings() const override;
  bool AllowsHighEntropyValues() override;
  bool AllowsEncryptedMedia() override;
  bool AllowsLocalNetwork(network::IPAddressSpace space) override;
  // WindowOrWorkerGlobalScope::crossOriginIsolated().
  bool CrossOriginIsolated() const { return CrossOriginIsolatedCapability(); }
  // Whether its agent cluster is cross-origin isolated, its page's, which its
  // capability ANDs with its document's cross-origin-isolated feature.
  bool AgentCrossOriginIsolated() const { return agent_cross_origin_isolated_; }
  void SetAgentCrossOriginIsolated(bool isolated) {
    agent_cross_origin_isolated_ = isolated;
  }
  // LocalDOMWindow::credentialless(): its document's policy container's.
  bool Credentialless() const;
  // LocalDOMWindow::originAgentCluster(): whether its agent cluster is keyed
  // by its origin.
  bool OriginAgentCluster() const { return AgentClusterOriginKeyed(); }
  // Whether its document is in a process of its origin's own, which Chrome
  // gives an origin whose Origin-Agent-Cluster header asked for an
  // origin-keyed agent cluster and got it, rather than its site's.
  void SetInOriginKeyedProcess(bool origin_keyed) {
    in_origin_keyed_process_ = origin_keyed;
  }
  bool OffscreenBuffering() const { return true; }
  CrashReportContext* CrashReport();
  mitto::Location* Location();
  mitto::History* History();
  BarProp* Locationbar() { return Bar(kLocationbar); }
  BarProp* Menubar() { return Bar(kMenubar); }
  BarProp* Personalbar() { return Bar(kPersonalbar); }
  BarProp* Scrollbars() { return Bar(kScrollbars); }
  BarProp* Statusbar() { return Bar(kStatusbar); }
  BarProp* Toolbar() { return Bar(kToolbar); }
  // The viewport's scroll offset, in CSS pixels, and what moves it, which
  // element_scrolling.cc defines beside Element's.
  double ScrollX();
  double ScrollY();
  double PageXOffset() { return ScrollX(); }
  double PageYOffset() { return ScrollY(); }
  v8::Local<v8::Promise> ScrollTo(double x, double y);
  v8::Local<v8::Promise> ScrollTo(const bindings::ScrollToOptions& options);
  v8::Local<v8::Promise> ScrollBy(double x, double y);
  v8::Local<v8::Promise> ScrollBy(const bindings::ScrollToOptions& options);
  mitto::VisualViewport* VisualViewport();
  // The same if VisualViewport() has made it, or null.
  mitto::VisualViewport* ExistingVisualViewport() const {
    return visual_viewport_.Get();
  }
  mitto::Viewport* Viewport();
  // Supplement<LocalDOMWindow>::From<ResizeObserverController>(): those that
  // the window's scripts made, or null while they have made none.
  ResizeObserverController* GetResizeObserverController() const {
    return resize_observer_controller_.Get();
  }
  ResizeObserverController& EnsureResizeObserverController();
  // Document::GetIntersectionObserverController(): those that observe an
  // element of the window's document, or null while there were none.
  IntersectionObserverController* GetIntersectionObserverController() const {
    return intersection_observer_controller_.Get();
  }
  IntersectionObserverController& EnsureIntersectionObserverController();
  mitto::StyleMedia* StyleMedia();
  mitto::Navigation* Navigation();
  CustomElementRegistry* CustomElements();
  // Its registry if CustomElements() has made it, as Blink's
  // MaybeCustomElements().
  CustomElementRegistry* ExistingCustomElements() const {
    return custom_elements_.Get();
  }
  // CSS.highlights: its HighlightRegistry, made the first time, as Blink's
  // HighlightRegistry::From() makes the window's supplement, also for a window
  // that its frame no longer shows.
  HighlightRegistry* Highlights();
  // What the events of the window's input say of their device, as Blink's
  // LocalDOMWindow::GetInputDeviceCapabilities() keeps it. No page sees it but
  // through UIEvent's sourceCapabilities.
  InputDeviceCapabilitiesConstants* GetInputDeviceCapabilities();
  // LocalDOMWindow::closewatcher_stack(): what a close request closes.
  CloseWatcherStack& GetCloseWatcherStack();
  // CSS.paintWorklet: its PaintWorklet, made the first time, as Blink's
  // PaintWorklet::From() makes the window's supplement, or null for a window
  // whose context has gone without one.
  mitto::PaintWorklet* PaintWorklet();
  // What makes the global scopes of its worklets. Without one, as in the Page
  // program given a script, the promise of an addModule() stays pending.
  void SetWorkletScopeFactory(WorkletScopeFactory* factory) {
    worklet_scope_factory_ = factory;
  }
  WorkletScopeFactory* GetWorkletScopeFactory() const {
    return worklet_scope_factory_;
  }
  uint32_t RequestIdleCallback(v8::Local<v8::Function> callback,
                               const bindings::IdleRequestOptions& options);
  void CancelIdleCallback(uint32_t handle);
  int32_t RequestAnimationFrame(v8::Local<v8::Function> callback);
  int32_t WebkitRequestAnimationFrame(v8::Local<v8::Function> callback);
  // webkitCancelAnimationFrame() too.
  void CancelAnimationFrame(int32_t handle);
  // The event that a listener of the window's context is called for, or
  // undefined outside one.
  v8::Local<v8::Value> Event() const;
  mitto::Crypto* Crypto();
  // The window's scheduler, made the first time.
  mitto::Scheduler* Scheduler();
  // The window's cookie store, made the first time.
  mitto::CookieStore* CookieStore();
  // The window's CookieStore, if a script has asked for it.
  mitto::CookieStore* GetCookieStoreIfExists() const {
    return cookie_store_.Get();
  }
  // The window's voices, made the first time, which asks for them.
  mitto::SpeechSynthesis* SpeechSynthesis();
  // trustedTypes: the policy factory of this global, made the first time, as
  // Blink's keeps one for its execution context.
  TrustedTypePolicyFactory* TrustedTypes();
  // GlobalCacheStorage::caches(): the window's CacheStorage, made the first
  // time, or null after throwing a SecurityError for a document whose origin
  // may not reach caches.
  mitto::CacheStorage* Caches(bindings::ExceptionState& exception_state);
  // GlobalIndexedDB::indexedDB(): the window's IDBFactory, made the first
  // time, which a document whose origin may not reach IndexedDB has too: its
  // calls throw.
  IDBFactory* IndexedDB();
  // fetchLater(), as fetch_later.h says.
  FetchLaterResult* FetchLater(const bindings::RequestOrUSVString& input,
                               const bindings::DeferredRequestInit& init,
                               bindings::ExceptionState& exception_state);
  // The deferred requests of fetchLater() that have not gone yet, made the
  // first time.
  const scoped_refptr<DeferredFetches>& GetDeferredFetches();
  // Those requests, or null before the first.
  const DeferredFetches* FindDeferredFetches() const {
    return deferred_fetches_.get();
  }
  // WindowLocalStorage and WindowSessionStorage, in dom_window_storage.cc.
  mitto::Storage* LocalStorage(bindings::ExceptionState& exception_state);
  mitto::Storage* SessionStorage(bindings::ExceptionState& exception_state);
  // window_messaging.cc: a structured clone of `value`, and a message to the
  // window itself, which frames will extend to other windows.
  v8::Local<v8::Value> StructuredClone(
      v8::Local<v8::Value> value,
      const bindings::StructuredSerializeOptions& options,
      bindings::ExceptionState& exception_state);
  void PostMessage(v8::Local<v8::Value> message,
                   const std::u16string& target_origin,
                   const std::vector<v8::Local<v8::Object>>& transfer,
                   bindings::ExceptionState& exception_state);
  void PostMessage(v8::Local<v8::Value> message,
                   const bindings::WindowPostMessageOptions& options,
                   bindings::ExceptionState& exception_state);

  // LocalDOMWindow::open() (window_open.cc): navigates the window to `url`
  // for a target that names it, _self, _top or _parent, and returns it; any
  // other target asks for a new window, which Chrome's pop-up blocker refuses
  // without the user's activation, so it returns null. document.open() with
  // three arguments calls it too.
  Window* Open(const std::u16string& url,
               const std::u16string& target,
               const std::u16string& features,
               bindings::ExceptionState& exception_state);

  // EventTarget:
  Window* ToWindow() override;

  // ExecutionContext:
  bool IsWindow() const override;
  FetchReferrerPolicy GetReferrerPolicy() const override;
  std::u16string Url() const override;
  EventTarget* ErrorEventTarget() override;
  ContentSecurityPolicy* GetContentSecurityPolicy() override;
  TrustedTypePolicyFactory* GetTrustedTypes() override;
  url::Origin GetSecurityOrigin() const override;
  url::Origin AgentClusterOrigin() const override;
  std::string StorageKey() const override;
  GURL CompleteUrl(std::u16string_view url) const override;
  GURL BaseUrl() const override;
  // The timers of geolocation's requests count too.
  size_t TimerCount() const override;

  // What the Page uses.
  mitto::Document& GetDocument() const { return *document_; }
  // Whether it has its document yet, which it has once its context is made
  // and set up.
  bool HasDocument() const { return document_; }
  // LocalDOMWindow::CanExecuteScripts(): whether its document's sandbox lets
  // scripts run. One that is about to run and may not is said to be blocked
  // in the console.
  bool CanExecuteScripts(bool about_to_execute);
  // Makes `document` the window's, and the window its document's.
  void SetDocument(mitto::Document* document);
  // Makes the global proxy and the global object of `context`, which was made
  // from Window's template, this window's wrappers, as Blink's
  // LocalWindowProxy::SetupWindowPrototypeChain() does.
  void AssociateWithContext(v8::Isolate* isolate,
                            v8::Local<v8::Context> context);
  // The context of the global proxy that is the window's wrapper, or empty
  // once the frame's next window has it, so that nothing takes that window's
  // context for this one's. A removed frame's window keeps it.
  v8::MaybeLocal<v8::Context> ContextOfGlobalProxy(v8::Isolate* isolate);
  // The entry of the session history that the window's document is at, as
  // Blink's DocumentLoader holds its HistoryItem: what history.state and
  // scrollRestoration read. None for a window that no Page program loaded,
  // such as the one of a Known Gap.
  const HistoryItem* CurrentHistoryItem() const {
    return current_history_item_.get();
  }
  HistoryItem* MutableCurrentHistoryItem() {
    return current_history_item_.get();
  }
  void SetCurrentHistoryItem(const HistoryItem& item);

  // The window's frame, which the Page sets while the window is its frame's,
  // and clears once another window takes its place.
  void SetFrame(mitto::Frame* frame) {
    lost_frame_ = !frame && (frame_ || lost_frame_);
    frame_ = frame;
  }
  mitto::Frame* GetFrame() const { return frame_; }
  // Whether the window has lost the frame that it had, as the window of a
  // removed, closed or replaced frame has, whose document Blink shuts down,
  // but for one that the back/forward cache keeps. The standalone program's
  // window, which never has a frame, has not.
  bool LostFrame() const { return lost_frame_ && !IsInBackForwardCache(); }

  // Frame::ScheduleFormSubmission(): the form submission planned for the
  // window's frame, which runs `navigate` from a task of the DOM manipulation
  // task source of `tasks`, the target's or, for a target of another process,
  // the form's, unless a newer one or CancelFormSubmission() has canceled it.
  // Returns its number, for CancelFormSubmission(number), which cancels it
  // only while it is the one planned.
  uint64_t ScheduleFormSubmission(WindowTasks* tasks,
                                  base::OnceClosure navigate);
  void CancelFormSubmission() { planned_form_submission_ = 0; }
  // Frame::IsFormSubmissionPending(): a form's submission has planned the
  // navigation of the window's frame, which has not started yet.
  bool IsFormSubmissionPending() const { return planned_form_submission_ != 0; }
  void CancelFormSubmission(uint64_t number) {
    if (planned_form_submission_ == number) {
      planned_form_submission_ = 0;
    }
  }
  // What drops the window's document from the back/forward cache that keeps
  // it, which the Page sets while the cache does: once a script tries to run
  // in its context, as Blink's LocalFrame::EvictFromBackForwardCache() does
  // then.
  void SetBackForwardCacheEviction(base::RepeatingClosure evict) {
    back_forward_cache_eviction_ = std::move(evict);
  }
  void EvictFromBackForwardCache() {
    if (back_forward_cache_eviction_) {
      back_forward_cache_eviction_.Run();
    }
  }
  // AddConsoleMessage() with Blink's discard_duplicates: nothing for a window
  // of no frame, or for a text that its page's console has had before, as
  // AddPolicyMessage() keeps them.
  void AddConsoleMessageDiscardingDuplicates(ConsoleLevel level,
                                             std::string text) {
    AddPolicyMessage(level, std::move(text), /*discard_duplicate=*/true);
  }
  // The same as AddConsoleMessage(), of a permissions policy: nothing for a
  // window of no frame, or for one that has been said so before, if a duplicate
  // is to be discarded, as FrameConsole discards it.
  void AddPolicyMessage(ConsoleLevel level,
                        std::string text,
                        bool discard_duplicate);
  // Whether its frame is under another.
  bool IsInFrame() const;
  // LocalFrame::LayoutZoomFactor(): the display's scale, or for a frame the
  // zoom that its element had when it last had a box, which has that scale in
  // it.
  float LayoutZoomFactor() const;
  // The size of a frame's viewport in CSS pixels, by the last layout around the
  // frame.
  gfx::SizeF ViewportSize() const;
  // LocalFrameView::SetLayoutSizeInternal(): the element of the window's frame
  // gives it a viewport of `size`, in layout's pixels.
  void SetLayoutSize(const gfx::Size& size);
  // The size that the element's box has before the frame's SVG document says
  // which one it wants. Only the size after it counts as the viewport's first.
  void SetProvisionalLayoutSize(const gfx::Size& size);
  // The frame has a new document, whose viewport is that of the box of `owner`,
  // the frame's element, and which hears nothing of it. `lays_out` brings the
  // document around up to date first. If that box is not laid out, a layout has
  // yet to say, though `is_known_in_blink` may tell that Blink's has by now.
  void TakeInitialLayoutSize(HTMLFrameOwnerElement& owner,
                             bool lays_out,
                             bool is_known_in_blink);
  bool IsTakingInitialLayoutSize() const {
    return is_taking_initial_layout_size_;
  }
  bool HasLayoutSize() const { return layout_size_.has_value(); }
  // Nothing here lays out on its own, so Blink's last frame may have given the
  // frame's viewport another size than ViewportSize(). What goes by the
  // viewport without a layout in Blink, as the choice of an image's source
  // does, has it updated first.
  bool IsViewportSizeOutdated() const;
  void UpdateViewportSize();
  // The window or its visual viewport has got a listener for `resize`, or an
  // image a source that goes by the viewport: if one of Blink's layouts gives
  // the viewport its first size from here on, one of mitto's does so then, and
  // not once something else asks for it.
  void AwaitFirstLayoutSize();
  // Whether that is still to come at the end of the document's load.
  bool AwaitsFirstLayoutSize() const {
    return awaits_first_layout_size_ && !HasLayoutSize();
  }
  // Whether the viewport has its first size, or has it in Blink by now.
  bool HasHadFirstLayoutSize() const {
    return HasLayoutSize() ||
           (!awaits_first_layout_size_ && HasHadFirstLayoutSizeInBlink());
  }
  // One of Blink's layouts gives it now, which nothing here waits for.
  void SetHasHadFirstLayoutSizeInBlink() {
    is_first_layout_size_known_in_blink_ = true;
  }
  // Document::EnqueueResizeEvent() and EnqueueVisualViewportResizeEvent(): the
  // next frame dispatches `resize` at the window and at its visual viewport.
  void EnqueueResizeEvents();
  // How many times the origin changes from its document's up to the top-level
  // frame's, through each frame between.
  size_t OriginChangesToTop() const;
  // LocalFrame::IsSameOrigin() negated: whether its origin differs from the
  // top-level frame's.
  bool IsCrossOriginToTop() const;
  // Frame::IsCrossOriginToOutermostMainFrame() negated: whether its origin
  // may access the top-level frame's (CanAccessFrame()), which
  // document.domain changes.
  bool CanAccessTop() const;
  // The process that Chrome has its document in.
  RendererProcess Process() const;
  // Puts its document in `process`, another than its origin's, as Chrome puts
  // a frame's error page in its process of error pages.
  void SetProcess(RendererProcess process) { process_ = std::move(process); }
  // What a navigation of the window's frame to another document asks the
  // Session through. Without one, as in the Page program given a script or
  // once the context is gone, such a navigation does not start.
  void SetNavigationClient(NavigationClient* client) {
    navigation_client_ = client;
  }
  NavigationClient* GetNavigationClient() const { return navigation_client_; }
  // The idle callbacks of the window's context, which go with it, as its
  // timers do.
  void SetIdleTasks(IdleTaskController* idle_tasks) {
    idle_tasks_ = idle_tasks;
  }
  // How many idle callbacks wait.
  size_t IdleCallbackCount() const;
  // The animation frame callbacks of the window's context, which go with it,
  // as its timers do.
  void SetAnimationFrames(AnimationFrameController* animation_frames);
  AnimationFrameController* GetAnimationFrames() const {
    return animation_frames_;
  }
  // How many animation frame callbacks, events and tasks wait for a frame.
  size_t AnimationFrameCallbackCount() const;
  // Whether an animation of the document waits for a frame, as one that is on
  // its way always does, or for the end of its delay or its end delay, when it
  // needs one, or whether a frame is to find out which the styles start.
  bool AnimationsNeedFrame() const;
  // `event` fires at `target` in the next animation frame, before its
  // callbacks, as Blink's Document::EnqueueAnimationFrameEvent() does. Nothing
  // fires in a window with no frames.
  void EnqueueAnimationFrameEvent(EventTarget& target, mitto::Event& event);
  // The same, unless an event of its type waits for `target` already.
  void EnqueuePerFrameEvent(EventTarget& target, mitto::Event& event);
  // `task` runs in the next animation frame, after its events and before its
  // callbacks, as Blink's Document::EnqueueAnimationFrameTask() has it.
  // Nothing runs in a window with no frames.
  void EnqueueAnimationFrameTask(base::OnceClosure task);
  // Whether the document has autofocus candidates, which its frames wait for.
  void SetHasAutofocusCandidates(bool has);
  // `update` runs where the next frame lays out its documents, also if that is
  // the one that runs now, and never in a window with no frames.
  void RequestLayoutInFrame(base::OnceClosure update);
  // The same for what goes by a change alone, which asks for no frame while one
  // is being made.
  void RequestLayoutForChange(base::OnceClosure update);
  // `steps` runs in the post-lifecycle steps of the next animation frame,
  // and never in a window with no frames.
  void RequestPostLifecycleSteps(base::OnceClosure steps);
  // Whether a frame came after the last change that can change a style.
  bool HadFrameSinceStyleChange() const;
  // AnimationFrameController's.
  std::optional<uint64_t> StyleChangeCountAfterFrame() const;
  bool HasHadTimeForFrame() const;
  bool HasHadFrameSince(const AnimationClock::Moment& moment) const;
  bool HasBegunFrameSince(const AnimationClock::Moment& moment) const;
  // Whether Chrome would have had one.
  bool HasHadTimeForFrameSinceStyleChange() const;
  // Whether one, here or in Chrome, may have come after `change`.
  bool MayHaveHadFrameSince(const StyleChangeTask& change) const;
  // The window's frames wait until its document is ready to render, as
  // LocalFrameView's lifecycle updates do, from a navigation's commit until
  // Document::BeginLifecycleUpdatesIfRenderingReady().
  void DeferLifecycleUpdates();
  void BeginLifecycleUpdates();
  bool LifecycleUpdatesDeferred() const;
  // How many scheduler.postTask() callbacks and scheduler.yield()
  // continuations wait.
  size_t ScheduledTaskCount() const;
  // The HTML Standard's current event of the window, which a dispatch sets
  // while it calls a listener.
  mitto::Event* CurrentEvent() const { return current_event_.Get(); }
  void SetCurrentEvent(mitto::Event* event) { current_event_ = event; }
  // The ID by which the Page names the window's document to its Session, the
  // context's ID (ExecutionContext::ContextId()).
  void SetDocumentId(uint64_t id) { SetContextId(id); }
  uint64_t DocumentId() const { return ContextId(); }
  // How the window's document loads, which performance.timing and the
  // navigation's entry read. Without one, as in the Page program given a
  // script, the window starts one at its time origin.
  void SetDocumentLoadTiming(DocumentLoadTiming* timing);
  DocumentLoadTiming& GetDocumentLoadTiming();
  // The window's module map and the rest of its module machinery, made the
  // first time, as Blink's Modulator::From() makes the context's.
  Modulator* GetModulator() override;

 private:
  // EventTarget:
  void ListenersChanged(std::u16string_view type) override;

  // The window's bars, each an object of its own, as Blink's are.
  enum BarKind : size_t {
    kLocationbar,
    kMenubar,
    kPersonalbar,
    kScrollbars,
    kStatusbar,
    kToolbar,
    kBarCount,
  };

  BarProp* Bar(BarKind kind);

  // LocalDOMWindow::GetViewportSize(), in CSS pixels.
  gfx::Size GetViewportSize();

  // Whether a layout of Blink's has given the viewport its first size by now,
  // and a frame has told the page of it.
  bool HasHadFirstLayoutSizeInBlink() const;

  // The size that SetLayoutSize() gave. Without one, the viewport has none.
  std::optional<gfx::Size> layout_size_;
  bool is_layout_size_provisional_ = false;
  bool is_taking_initial_layout_size_ = false;
  bool awaits_first_layout_size_ = false;
  bool is_first_layout_size_known_in_blink_ = false;
  // When the frame's document came, its initial one with the window.
  AnimationClock::Moment document_came_ = AnimationClock::CurrentMoment();

  cppgc::Member<mitto::Document> document_;
  cppgc::Member<mitto::Performance> performance_;
  cppgc::Member<mitto::Navigator> navigator_;
  cppgc::Member<mitto::Screen> screen_;
  cppgc::Member<CrashReportContext> crash_report_;
  cppgc::Member<mitto::Location> location_;
  cppgc::Member<mitto::History> history_;
  // In the object, not in a std::vector's buffer, for cppgc to trace.
  std::array<cppgc::Member<BarProp>, kBarCount> bars_;
  cppgc::Member<mitto::VisualViewport> visual_viewport_;
  cppgc::Member<mitto::Viewport> viewport_;
  cppgc::Member<ResizeObserverController> resize_observer_controller_;
  cppgc::Member<IntersectionObserverController>
      intersection_observer_controller_;
  cppgc::Member<mitto::StyleMedia> style_media_;
  cppgc::Member<mitto::Navigation> navigation_;
  cppgc::Member<Modulator> modulator_;
  cppgc::Member<CustomElementRegistry> custom_elements_;
  cppgc::Member<HighlightRegistry> highlights_;
  cppgc::Member<InputDeviceCapabilitiesConstants> input_capabilities_;
  cppgc::Member<CloseWatcherStack> close_watcher_stack_;
  cppgc::Member<mitto::PaintWorklet> paint_worklet_;
  raw_ptr<WorkletScopeFactory> worklet_scope_factory_ = nullptr;
  cppgc::Member<mitto::Crypto> crypto_;
  cppgc::Member<mitto::Scheduler> scheduler_;
  cppgc::Member<mitto::CookieStore> cookie_store_;
  cppgc::Member<mitto::SpeechSynthesis> speech_synthesis_;
  cppgc::Member<mitto::CacheStorage> caches_;
  cppgc::Member<TrustedTypePolicyFactory> trusted_types_;
  cppgc::Member<IDBFactory> indexed_db_;
  bool agent_cross_origin_isolated_ = false;
  bool in_origin_keyed_process_ = false;
  std::optional<RendererProcess> process_;
  cppgc::Member<mitto::Storage> local_storage_;
  cppgc::Member<mitto::Storage> session_storage_;
  cppgc::Member<DocumentLoadTiming> document_load_timing_;
  cppgc::Member<mitto::Event> current_event_;
  raw_ptr<NavigationClient> navigation_client_ = nullptr;
  std::unique_ptr<HistoryItem> current_history_item_;
  raw_ptr<mitto::Frame> frame_ = nullptr;
  bool lost_frame_ = false;
  // The form submission planned now, 0 for none, and the last one numbered.
  uint64_t planned_form_submission_ = 0;
  uint64_t last_form_submission_ = 0;
  base::RepeatingClosure back_forward_cache_eviction_;
  // The name of the Page program's own window, which has no frame to keep it.
  std::u16string frameless_name_;
  // DOMWindow's window_is_closing_: whether close() asked for its page to
  // close, which closed reads before the page has.
  bool window_is_closing_ = false;
  raw_ptr<IdleTaskController> idle_tasks_ = nullptr;
  raw_ptr<AnimationFrameController> animation_frames_ = nullptr;
  scoped_refptr<DeferredFetches> deferred_fetches_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WINDOW_H_
