// Copyright 2024 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// Upstream: third_party/blink/renderer/core/frame/frame.h
// Upstream: third_party/blink/renderer/core/frame/frame.cc
// Upstream: third_party/blink/renderer/core/page/frame_tree.cc

#include "mitto/dom/frame.h"

#include <algorithm>
#include <string_view>
#include <vector>

#include "base/functional/function_ref.h"
#include "base/hash/hash.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/close_watcher.h"
#include "mitto/dom/document.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/page_animator.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/visual_viewport.h"
#include "mitto/dom/window.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "ui/gfx/geometry/size.h"

namespace mitto {
namespace {

// `frame` and those below it, in tree order, as FrameTree::TraverseNext() goes
// through them.
void ForEachFrame(Frame& frame, base::FunctionRef<void(Frame&)> visit) {
  visit(frame);
  for (size_t i = 0; i < frame.ChildCount(); ++i) {
    ForEachFrame(*frame.ChildAt(i), visit);
  }
}

}  // namespace

Frame::Frame() = default;
Frame::~Frame() = default;

RemoteWindow* Frame::RemoteWindowFor(const RendererProcess& viewer) {
  std::erase_if(remote_windows_,
                [](const cppgc::WeakPersistent<RemoteWindow>& window) {
                  return !window;
                });
  for (const cppgc::WeakPersistent<RemoteWindow>& window : remote_windows_) {
    if (IsInSameProcess(window->Viewer(), viewer)) {
      return window.Get();
    }
  }
  auto* const window =
      bindings::MakeGarbageCollected<RemoteWindow>(viewer, DomWindow());
  remote_windows_.emplace_back(window);
  return window;
}

void Frame::DidShowDocument(Window& window) {
  // A document of the parent's origin shares the parent's quota of
  // fetchLater(), so the frame's element reserves none for it, as Document's
  // constructor has HTMLFrameOwnerElement::MaybeClearDeferredFetchPolicy() do.
  // Upstream: third_party/blink/renderer/core/fetch/fetch_later_util.cc
  if (HTMLFrameOwnerElement* const owner = Owner()) {
    const Window* const parent_window =
        Parent() ? Parent()->DomWindow() : nullptr;
    if (parent_window && window.GetSecurityOrigin().IsSameOriginWith(
                             parent_window->GetSecurityOrigin())) {
      owner->SetDeferredFetchPolicy(DeferredFetchPolicy::kDisabled);
    }
    // LocalFrame::CreateView(): Blink's view of a new document has its size
    // before the document is there if the element's box is laid out, which a
    // frame of Chrome's sees to. One since the last layout here has seen what
    // changed after it.
    window.TakeInitialLayoutSize(
        *owner,
        /*lays_out=*/parent_window && owner->LaidOutFrameSize() &&
            parent_window->HasHadFrameSince(owner->GetDocument().LastLayout()),
        /*is_known_in_blink=*/parent_window &&
            parent_window->HasHadFrameSince(created_));
    // Its root may refuse the zoom once it is there, but not the one that the
    // box has given Blink's view by now.
    if (window.GetDocument().IsSVGDocument()) {
      owner->UpdateFrameZoom();
    }
  }
  // A window that the document took over has its listeners still, which only
  // the last document has laid out for.
  const VisualViewport* const visual_viewport = window.ExistingVisualViewport();
  if (!window.GetDocument().ExistingFrameScrolling() &&
      (window.HasEventListeners(u"resize") ||
       (visual_viewport && visual_viewport->HasEventListeners(u"resize")))) {
    window.GetDocument().EnsureFrameScrolling().ResizeListenersChanged();
  }
  const RendererProcess process = window.Process();
  std::erase_if(remote_windows_,
                [&](const cppgc::WeakPersistent<RemoteWindow>& remote_window) {
                  if (!remote_window) {
                    return true;
                  }
                  const bool replaced =
                      IsInSameProcess(remote_window->Viewer(), process);
                  remote_window->SetCurrentWindow(replaced ? nullptr : &window);
                  return replaced;
                });
}

Frame* Frame::Opener() const {
  // A frame that has gone, whose window has lost it, opens nothing any more.
  return opener_ && opener_->DomWindow() &&
                 opener_->DomWindow()->GetFrame() == opener_.get()
             ? opener_.get()
             : nullptr;
}

void Frame::SetOpener(Frame* opener) {
  opener_ = opener ? opener->weak_factory_.GetWeakPtr() : nullptr;
}

bool Frame::AddPolicyMessage(const std::string& text, bool discard_duplicate) {
  constexpr size_t kMaxMessages = 1000;
  const size_t hash = base::FastHash(text);
  if (discard_duplicate && std::ranges::contains(policy_messages_, hash)) {
    return false;
  }
  if (policy_messages_.size() == kMaxMessages) {
    policy_messages_.pop_front();
  }
  policy_messages_.push_back(hash);
  return true;
}

Frame& Frame::Top() {
  Frame* frame = this;
  while (Frame* const parent = frame->Parent()) {
    frame = parent;
  }
  return *frame;
}

void Frame::NotifyUserActivation() {
  // NotifyUserActivationInFrameTree().
  for (Frame* frame = this; frame; frame = frame->Parent()) {
    frame->NotifyUserActivationInFrame();
  }
  // See the "Same-origin Visibility" section in Blink's UserActivationState.
  const Window* const window = DomWindow();
  if (!window || !window->HasDocument()) {
    return;
  }
  ForEachFrame(Top(), [window](Frame& frame) {
    const Window* const other = frame.DomWindow();
    if (other && other->HasDocument() && Window::CanAccess(*window, *other)) {
      frame.NotifyUserActivationInFrame();
    }
  });
}

void Frame::NotifyUserActivationInFrame() {
  user_activation_state_.Activate();
  // LocalFrame::SetHadUserInteraction().
  history_user_activation_state_.Activate();
  if (Window* const window = DomWindow()) {
    window->GetCloseWatcherStack().SetHadUserInteraction(true);
  }
}

void Frame::ConsumeHistoryUserActivation() {
  ForEachFrame(Top(), [](Frame& frame) {
    frame.history_user_activation_state_.Consume();
  });
}

bool Frame::ConsumeTransientUserActivation() {
  // ConsumeTransientUserActivationInFrameTree().
  const bool was_active = HasTransientUserActivation();
  ForEachFrame(Top(), [](Frame& frame) {
    frame.user_activation_state_.ConsumeIfActive();
  });
  return was_active;
}

void Frame::ResetUserActivation(bool keeps_sticky) {
  keeps_sticky = keeps_sticky && HasStickyUserActivation();
  user_activation_state_.Clear();
  if (keeps_sticky) {
    user_activation_state_.SetHasBeenActive();
  }
}

bool Frame::KeepsStickyUserActivation(const url::Origin& from,
                                      const url::Origin& to) const {
  // At the top level it is StickyUserActivationAcrossSameOriginNavigation,
  // which is stable.
  // Upstream: content/browser/renderer_host/navigation_request.cc
  if (from.IsSameOriginWith(to)) {
    return true;
  }
  return Parent() && !from.opaque() && !to.opaque() &&
         from.scheme() == to.scheme() &&
         net::registry_controlled_domains::SameDomainOrHost(
             from, to,
             net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
}

PageAnimator& Frame::GetPageAnimator() {
  Frame& top = Top();
  if (!top.page_animator_) {
    top.page_animator_ = std::make_unique<PageAnimator>(top);
  }
  return *top.page_animator_;
}

FocusController& Frame::GetFocusController() {
  Frame& top = Top();
  if (!top.focus_controller_) {
    top.focus_controller_ = std::make_unique<FocusController>(top);
  }
  return *top.focus_controller_;
}

FrameWidget& Frame::GetFrameWidget() {
  Frame& top = Top();
  if (!top.widget_) {
    top.widget_ = std::make_unique<FrameWidget>(top);
  }
  return *top.widget_;
}

FocusController* Frame::ExistingFocusController() {
  return Top().focus_controller_.get();
}

namespace {

// Blink's FrameClient::InShadowTree(): whether the frame's element is in a
// shadow tree.
bool InShadowTree(const Frame& frame) {
  const HTMLFrameOwnerElement* const owner = frame.Owner();
  return owner && owner->IsInShadowTree();
}

}  // namespace

Frame* Frame::ScopedChild(std::u16string_view name) const {
  if (name.empty()) {
    return nullptr;
  }
  for (size_t index = 0; index < ChildCount(); ++index) {
    Frame* const child = ChildAt(index);
    if (!InShadowTree(*child) && child->Name() == name) {
      return child;
    }
  }
  return nullptr;
}

size_t Frame::ScopedChildCount() const {
  size_t count = 0;
  for (size_t index = 0; index < ChildCount(); ++index) {
    if (!InShadowTree(*ChildAt(index))) {
      ++count;
    }
  }
  return count;
}

Frame* Frame::ScopedChild(size_t index) const {
  for (size_t child_index = 0; child_index < ChildCount(); ++child_index) {
    Frame* const child = ChildAt(child_index);
    if (InShadowTree(*child)) {
      continue;
    }
    if (index == 0) {
      return child;
    }
    --index;
  }
  return nullptr;
}

bool Frame::IsDescendantOf(const Frame& other) const {
  for (const Frame* frame = this; frame; frame = frame->Parent()) {
    if (frame == &other) {
      return true;
    }
  }
  return false;
}

SandboxFlags Frame::PendingSandboxFlags() const {
  const HTMLFrameOwnerElement* const owner = Owner();
  const Frame* const parent = Parent();
  const Window* const window = parent ? parent->DomWindow() : nullptr;
  // A top-level frame has its window's, which its opener's sandbox gave it.
  if (!parent) {
    return window_sandbox_flags_;
  }
  return (owner ? owner->GetSandboxFlags() : SandboxFlags::kNone) |
         (window && window->HasDocument()
              ? window->GetDocument().GetSandboxFlags()
              : SandboxFlags::kNone);
}

}  // namespace mitto
