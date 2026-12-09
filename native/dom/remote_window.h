// Copyright 2014 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The frames of other sites, and the sandboxed ones, which Chrome's site
// isolation keeps in processes of their own. A document has such a frame as a
// RemoteFrame, whose RemoteDOMWindow stays the frame's while its documents come
// and go, until one of the document's own site takes the frame into this
// process, where it has a LocalDOMWindow for each of them. A Page's documents
// are all in one process, so a window here is its document's alone, and what a
// script of another site would have of its frame instead is this.
//
// Upstream: third_party/blink/renderer/core/frame/remote_dom_window.h
// Upstream: content/browser/site_info.cc

#ifndef MITTO_DOM_REMOTE_WINDOW_H_
#define MITTO_DOM_REMOTE_WINDOW_H_

#include "url/origin.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Window;

// The process that Chrome has a document in: its site's, where an opaque origin
// counts as the one it was made for, or, with kIsolateSandboxedIframes, its
// origin's own for the documents that a sandbox gives an opaque origin, or
// its origin's own for one that Document-Isolation-Policy isolates, as the
// AgentClusterKey of its SiteInfo is then keyed by its origin with a
// CrossOriginIsolationKey, or its origin's own for one whose origin an
// Origin-Agent-Cluster header gave an origin-keyed agent cluster in its
// browsing instance, as SiteInfo then requires an origin-keyed process.
struct RendererProcess {
  url::Origin origin;
  bool sandboxed = false;
  bool isolated_by_document_policy = false;
  bool origin_keyed = false;
  // Chrome's process of frames' error pages, which ComputeErrorPageProcess()
  // gives each of them with kIsolateSubframeErrorPages, and no other document.
  bool error_pages = false;
};

// Whether the two are one process.
bool IsInSameProcess(const RendererProcess& a, const RendererProcess& b);

// The window of a frame in the process `viewer`, which is not its own
// document's: Blink's RemoteDOMWindow.
class RemoteWindow final : public cppgc::GarbageCollected<RemoteWindow> {
 public:
  // What `window`'s frame is in `viewer`, or null if that is its own process,
  // or the window is not its frame's now.
  static RemoteWindow* From(const Window& window,
                            const RendererProcess& viewer);

  RemoteWindow(RendererProcess viewer, Window* window);

  RemoteWindow(const RemoteWindow&) = delete;
  RemoteWindow& operator=(const RemoteWindow&) = delete;

  ~RemoteWindow();

  void Trace(cppgc::Visitor* visitor) const;

  const RendererProcess& Viewer() const { return viewer_; }
  // The frame's window, its last if it was removed, whose WindowProxy is the
  // frame's. Null once the frame has shown a document of the viewer's process,
  // and so has another window there.
  Window* CurrentWindow() const { return window_.Get(); }
  void SetCurrentWindow(Window* window) { window_ = window; }

 private:
  const RendererProcess viewer_;
  cppgc::Member<Window> window_;
};

}  // namespace mitto

#endif  // MITTO_DOM_REMOTE_WINDOW_H_
