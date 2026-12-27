// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999-2001 Lars Knoll <knoll@kde.org>
//                     1999-2001 Antti Koivisto <koivisto@kde.org>
//                     2000-2001 Simon Hausmann <hausmann@kde.org>
//                     2000-2001 Dirk Mueller <mueller@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Simon Hausmann <hausmann@kde.org>
//                     2000 Stefan Schimanski <1Stein@gmx.de>
//                     2001 George Staikos <staikos@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov <ap@nypop.com>
// Copyright (C) 2008 Google Inc.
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
//
// A frame of a Page as the DOM sees it, Blink's Frame with its FrameTree: a
// browsing context with a window, a place in the Page's frame tree, the
// element that holds it in its parent's document, and a name. The Page
// program's frames are its frames (page_frame.h).
//
// Upstream: third_party/blink/renderer/core/frame/frame.h
// Upstream: third_party/blink/renderer/core/frame/frame.cc
// Upstream: third_party/blink/renderer/core/page/frame_tree.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame.cc

#ifndef MITTO_DOM_FRAME_H_
#define MITTO_DOM_FRAME_H_

#include <stddef.h>

#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "mitto/dom/animation/animation_clock.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/dom/user_activation_state.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

enum class FetchReferrerPolicy;
class HTMLFrameOwnerElement;
class FocusController;
class FrameWidget;
class NavigationRateLimiter;
class PageAnimator;
class RemoteWindow;
struct RendererProcess;
class Window;

// What a new window takes of window.open()'s features, as Blink's
// CreateNewWindow() hands them to ChromeClient::CreateWindow().
struct NewWindowParams {
  // Its name, which a later navigation may target: empty for _blank.
  std::u16string name;
  // Whether noopener or noreferrer asked for no opener, so that the opener's
  // renderer copies none of its sessionStorage for it.
  bool noopener = false;
  // Whether it has no opener, as noopener asked, or as Chrome's browser
  // decides for a window that a credentialless document opens, which the
  // browser opens in a browsing context group of its own.
  bool opener_suppressed = false;
  // WebWindowFeatures::is_popup: a popup rather than a tab, whose bars are
  // not visible to its pages.
  bool popup = false;
  // Whether the opener's frame had transient user activation as it asked, which
  // the pop-up blocker lets a window open for.
  bool user_gesture = false;
  // What its documents take of the opener's sandbox, which the opener's
  // allow-popups-to-escape-sandbox leaves out.
  SandboxFlags sandbox_flags = SandboxFlags::kNone;
};

class Frame {
 public:
  Frame(const Frame&) = delete;
  Frame& operator=(const Frame&) = delete;

  // The frame's current window.
  virtual Window* DomWindow() const = 0;
  // The frame whose document holds this one's element, or null for the
  // top-level frame.
  virtual Frame* Parent() const = 0;
  // The frame's children, in the order they were made, as Blink's FrameTree
  // keeps them, which window[i] reads.
  virtual size_t ChildCount() const = 0;
  virtual Frame* ChildAt(size_t index) const = 0;
  // The element that holds the frame, or null for the top-level frame.
  virtual HTMLFrameOwnerElement* Owner() const = 0;
  // The browsing context's name, which window.name reads and writes, and
  // which it keeps across its documents.
  virtual const std::u16string& Name() const = 0;
  virtual void SetName(std::u16string name) = 0;
  // Whether the frame still loads its document, which its parent's load
  // event waits for, as Blink's Frame::IsLoading() says.
  virtual bool IsLoading() const = 0;

  // LocalFrameClient::CreateFrame(): a new child of this frame, held by
  // `owner` and named `name`, whose first window has an initial about:blank of
  // this frame's document's origin. Null if this frame can have no more.
  virtual Frame* CreateChildFrame(HTMLFrameOwnerElement& owner,
                                  std::u16string name) = 0;
  // FrameLoader::StartNavigation() for a navigation that the frame's element
  // starts to `url`, as its src gives it, from its parent's window, with the
  // referrer policy that its referrerpolicy gave as the element asked, in
  // place of the frame's entry for `replace_current_item`, as an object's and
  // an embed's are.
  virtual void NavigateFromOwner(const GURL& url,
                                 FetchReferrerPolicy referrer_policy,
                                 bool replace_current_item) = 0;
  // HTMLFrameOwnerElement::DisconnectContentFrame(): the frame's documents
  // unload, its window's context goes, and it leaves the frame tree, with
  // its own children. The frame lives on until the task ends, for a script
  // of it that still runs, and so do its window's timers, callbacks and
  // fetches, which stop at once.
  virtual void Detach() = 0;
  // What counts the navigations that the frame's documents start, which it
  // keeps across them, as Blink's Frame::navigation_rate_limiter().
  virtual NavigationRateLimiter& GetNavigationRateLimiter() = 0;
  // HTMLIFrameElement::DidChangeAttributes(): an attribute of the frame's
  // element that the browser hears of has changed, its csp or credentialless
  // attribute, its src, id or name. What the browser keeps of them, the csp
  // value and whether the element is credentialless, holds from the frame's
  // next navigation on.
  virtual void DidChangeIframeAttributes() = 0;
  // PopupBlockerTabHelper::AddBlockedPopup(): Chrome's pop-up blocker has
  // refused a window that the frame's document asked to open, which keeps the
  // page of its top-level frame out of the back/forward cache when that frame
  // next commits another document, if the browser takes the ask from the
  // frame: not once the page is in the cache, as RenderFrameHostImpl::
  // IsActive() is false then.
  virtual void AddBlockedPopup() = 0;
  // ChromeClient::CreateWindow(): a new window, whose top-level frame this
  // returns, opened by this frame's document as `params` asks, whose first
  // window has an initial about:blank of this frame's document's origin, or an
  // opaque one for no opener or a sandbox that makes its origin opaque. Null if
  // the Page may open none: Chrome's pop-up blocker refuses every window that
  // no user activation lets open, but in a Session that allows pop-ups. One
  // that opens uses the activation up.
  virtual Frame* CreateNewWindow(const NewWindowParams& params) = 0;
  // Page::RelatedPages(): the top-level frames of the other windows of this
  // frame's browsing context group, in the order they opened, but those that
  // close, which no name finds.
  virtual std::vector<Frame*> RelatedPages() = 0;
  // Page::OpenedByDOM(): whether a script opened the window of this frame's
  // tree.
  virtual bool OpenedByDom() const = 0;
  // RendererContentSettings::allow_popup of the frame's document: whether the
  // Session allows pop-ups, as Chrome's content setting "Sites can send
  // pop-ups and use redirects" does, which also lets the frame navigate its
  // top-level frame with no user activation.
  virtual bool AllowsPopups() const = 0;
  // The sessionStorage namespace of the window of this frame's tree, as
  // Blink's Page keeps one: the window's ID, kOwnWindow for the Page's own.
  virtual uint64_t SessionStorageNamespace() const = 0;
  // Whether a script may close the window of this frame's tree, a popup, and
  // if not, reports the Known Gap of window.close(): the Page's own window.
  virtual bool MayCloseWindow() = 0;
  // Page::CloseSoon(): the window of this frame's tree, a top-level one,
  // stops loading and closes from a later task, as Chrome's browser closes
  // the window that its renderer asks to.
  virtual void CloseSoon() = 0;
  // XSLTProcessor::CreateDocumentFromSource() with a frame: `source`, the
  // result of the transform that the frame's document's xml-stylesheet
  // processing instruction asked for, of `mime_type` and in the encoding
  // that xsl:output named, if any, commits as a new document in place of the
  // frame's, at its URL, in a new window of its origin, as Blink's
  // FrameLoader::CommitNavigation() commits it with CommitReason::kXSLT.
  virtual void CommitXsltResult(
      std::u16string source,
      const std::u16string& mime_type,
      const std::optional<std::u16string>& encoding) = 0;
  // ScriptController::ExecuteJavaScriptURL() with a string: `result`, what a
  // javascript: URL's script gave, commits as an HTML document in UTF-8 in
  // place of the frame's, at its URL, of its origin, in its window for the
  // initial about:blank and otherwise in a new one, as Blink's
  // FrameLoader::CommitNavigation() commits it with
  // CommitReason::kJavascriptUrl.
  virtual void CommitJavaScriptUrlResult(std::u16string result) = 0;

  // The frame's window in the process of `viewer`'s documents, another than
  // its own document's, the same for as long as a message holds it.
  RemoteWindow* RemoteWindowFor(const RendererProcess& viewer);
  // The top-level frame of this one's tree.
  Frame& Top();
  // What runs the animation frames of the documents of this frame's tree, as
  // Blink's Page holds its PageAnimator, which the top-level frame holds.
  PageAnimator& GetPageAnimator();
  // Which frame of this frame's tree has the focus, as Blink's Page holds its
  // FocusController, which the top-level frame holds.
  FocusController& GetFocusController();
  // The top-level frame's controller if a document of its tree has asked for
  // it, or null, while none has moved the focus.
  FocusController* ExistingFocusController();
  // What gets the user's input in the window of this frame's tree, which the
  // top-level frame holds.
  FrameWidget& GetFrameWidget();
  base::WeakPtr<Frame> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }
  // FrameTree::ScopedChild(): the first child whose name is `name`, or null,
  // of the children whose element is in no shadow tree, which a window's
  // length, indices and names leave out. No child has an empty name.
  Frame* ScopedChild(std::u16string_view name) const;
  // ScopedChildCount() and ScopedChild(index): those children, counted.
  size_t ScopedChildCount() const;
  Frame* ScopedChild(size_t index) const;
  // Whether this frame is `other` or one of its descendants.
  bool IsDescendantOf(const Frame& other) const;
  // What the frame withholds from a document that it navigates to now: its
  // element's sandbox, and what its parent's document has withheld, as Chrome's
  // FrameTreeNode::SetPendingFramePolicy() puts them together.
  SandboxFlags PendingSandboxFlags() const;
  // Keeps that the console is told `text` through this frame, the top-level
  // one, among the latest messages, as Blink's ConsoleMessageStorage keeps
  // them until the frame navigates. False, and nothing kept, for one that is
  // there already, if a duplicate is to be discarded.
  bool AddPolicyMessage(const std::string& text, bool discard_duplicate);

  // The frame whose script opened this one's name with window.open(), while it
  // is there, or null, which window.opener reads.
  Frame* Opener() const;
  void SetOpener(Frame* opener);

  // Page::GetWindowFeatures().is_popup: whether this frame's window is a
  // popup, whose bars are not visible, as its top-level frame says.
  bool IsPopup() { return Top().popup_; }
  // A top-level frame's window is a popup, and its documents take
  // `sandbox_flags` of its opener's sandbox, as Chrome's browser gives the
  // main frame of a window that CreateNewWindow() made.
  void SetNewWindowPolicy(bool popup, SandboxFlags sandbox_flags) {
    popup_ = popup;
    window_sandbox_flags_ = sandbox_flags;
  }
  // Blink's LocalFrame::HasTransientUserActivation() and
  // HasStickyUserActivation(): whether a user's input activated the frame in
  // the last five seconds and nothing has consumed that since, and whether one
  // ever did.
  bool HasTransientUserActivation() const {
    return user_activation_state_.IsActive();
  }
  bool HasStickyUserActivation() const {
    return user_activation_state_.HasBeenActive();
  }
  // LocalFrame::NotifyUserActivation(): input in this frame activates it, its
  // ancestors, and the frames of its tree that its document may reach.
  void NotifyUserActivation();
  // LocalFrame::ConsumeTransientUserActivation(): consumes the transient
  // activation of each frame of the tree, and returns whether this one had one.
  bool ConsumeTransientUserActivation();
  // LocalFrame::IsHistoryUserActivationActive() and
  // ConsumeHistoryUserActivation(), which consumes that of each frame of the
  // tree.
  bool IsHistoryUserActivationActive() const {
    return history_user_activation_state_.IsActive();
  }
  void ConsumeHistoryUserActivation();

  // Blink's LocalFrame::IsNavigationAllowed(): no navigation of the frame
  // starts while a FrameNavigationDisabler holds it.
  bool IsNavigationAllowed() const { return navigation_disable_count_ == 0; }

 protected:
  Frame();
  virtual ~Frame();

  // The frame shows the document of `window`, whose window takes the place of
  // the frame's remote one in its process.
  void DidShowDocument(Window& window);
  // DocumentLoader::CommitNavigation(): the frame's new document starts with no
  // activation, or keeps the sticky one of the document before it.
  void ResetUserActivation(bool keeps_sticky);
  // NavigationRequest's should_have_sticky_user_activation: whether a document
  // of `to` in the place of one of `from` keeps it, which one of the same
  // origin does, and in a frame below the top one of the same site. Chrome
  // leaves out a navigation of the top-level frame that its browser starts,
  // which a Page has only one of, its first.
  bool KeepsStickyUserActivation(const url::Origin& from,
                                 const url::Origin& to) const;
  // What a page takes into the back/forward cache and out again.
  const UserActivationState& user_activation_state() const {
    return user_activation_state_;
  }
  void RestoreUserActivation(const UserActivationState& state) {
    user_activation_state_ = state;
  }
  // The frame's remote windows stay with the window that it shows now, as
  // Chrome's browser deletes the proxies of a browsing instance that a
  // top-level frame leaves for its Cross-Origin-Opener-Policy.
  void ForgetRemoteWindows() { remote_windows_.clear(); }
  void ClearPolicyMessages() { policy_messages_.clear(); }

 private:
  friend class FrameNavigationDisabler;

  // Frame::NotifyUserActivationInFrame().
  void NotifyUserActivationInFrame();

  // When its element got it.
  const AnimationClock::Moment created_ = AnimationClock::CurrentMoment();
  int navigation_disable_count_ = 0;
  UserActivationState user_activation_state_;
  HistoryUserActivationState history_user_activation_state_;
  // The hashes of the latest messages of permissions policies.
  std::deque<size_t> policy_messages_;
  // One for each process, for the frame's document now.
  std::vector<cppgc::WeakPersistent<RemoteWindow>> remote_windows_;
  base::WeakPtr<Frame> opener_;
  // A top-level frame's: whether its window is a popup, and what its opener's
  // sandbox gives each of its documents.
  bool popup_ = false;
  SandboxFlags window_sandbox_flags_ = SandboxFlags::kNone;
  // The top-level frame's, once a document of its tree asks for a frame.
  std::unique_ptr<PageAnimator> page_animator_;
  // The top-level frame's, once a document of its tree asks which element has
  // the focus.
  std::unique_ptr<FocusController> focus_controller_;
  // The top-level frame's, once its window has had input.
  std::unique_ptr<FrameWidget> widget_;
  base::WeakPtrFactory<Frame> weak_factory_{this};
};

// Blink's FrameNavigationDisabler: while a frame's document commits, a script
// of its old document or of its frames, which unload, starts no navigation of
// it.
class FrameNavigationDisabler {
 public:
  explicit FrameNavigationDisabler(Frame& frame) : frame_(frame) {
    ++frame_->navigation_disable_count_;
  }
  FrameNavigationDisabler(const FrameNavigationDisabler&) = delete;
  FrameNavigationDisabler& operator=(const FrameNavigationDisabler&) = delete;
  ~FrameNavigationDisabler() { --frame_->navigation_disable_count_; }

 private:
  const raw_ref<Frame> frame_;
};

}  // namespace mitto

#endif  // MITTO_DOM_FRAME_H_
