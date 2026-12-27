// Copyright 2026 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 1998, 1999 Torben Weis <weis@kde.org>
//                     1999 Lars Knoll <knoll@kde.org>
//                     1999 Antti Koivisto <koivisto@kde.org>
//                     2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2009 Google Inc. All rights reserved.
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
// Copyright (C) 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008 Alp Toker <alp@atoker.com>
// Copyright (C) Research In Motion Limited 2009. All rights reserved.
// Copyright (C) 2011 Kris Jordan <krisjordan@gmail.com>
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@gmail.com>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
// Copyright (C) 2003, 2009, 2012 Apple Inc. All rights reserved.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@web.de>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.
//
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
// Upstream: third_party/blink/renderer/core/frame/root_frame_viewport.cc
// Upstream: third_party/blink/renderer/core/loader/document_loader.h
// Upstream: third_party/blink/renderer/core/loader/frame_loader.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h

#include "mitto/dom/navigation_scroll.h"

#include <utility>

#include "base/auto_reset.h"
#include "mitto/dom/document.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/navigation.h"
#include "mitto/dom/navigation_client.h"
#include "mitto/dom/window.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/scroll_anchor.h"
#include "mitto/layout/scrollable_area.h"

namespace mitto {

namespace {

// FrameLoader::NeedsHistoryItemRestore(): whether a navigation of `type` comes
// back to an entry.
bool NeedsHistoryItemRestore(FrameLoadType type) {
  return type == FrameLoadType::kBackForward || type == FrameLoadType::kReload;
}

// The viewport's area, or null if it has never scrolled or has no box.
ScrollableArea* ViewportArea(const Document& document) {
  const LayoutView* const view = document.GetLayoutView();
  return view ? view->GetScrollableArea() : nullptr;
}

// Whether a viewport that nothing has scrolled is where `view_state` has it.
bool IsAtStart(const HistoryItem::ViewState& view_state) {
  return view_state.scroll_offset.IsZero() &&
         view_state.anchor_selector.empty();
}

}  // namespace

NavigationScroll::NavigationScroll(Document& document) : document_(&document) {}

NavigationScroll::~NavigationScroll() = default;

void NavigationScroll::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(fragment_anchor_);
}

void NavigationScroll::RestoreScrollPosition() {
  const Window* const window = document_->DefaultView();
  const HistoryItem* const item =
      window ? window->CurrentHistoryItem() : nullptr;
  if (item && item->view_state) {
    RestoreScrollPosition(document_->LoadType(), *item->view_state,
                          item->scroll_restoration);
  }
}

void NavigationScroll::DidFinishLoading() {
  // Retry restoring the scroll offset, since finishing loading disables content
  // size clamping.
  RestoreScrollPosition();
  // The anchor waits for one layout more, which ends its scrolls.
  ScheduleAnimation();
}

void NavigationScroll::ProcessFragmentOfNewDocument(const GURL& url) {
  ProcessFragment(url, document_->LoadType(),
                  /*is_same_document_navigation=*/false);
}

void NavigationScroll::ProcessScrollForSameDocumentNavigation(
    const GURL& url,
    FrameLoadType load_type,
    const std::optional<HistoryItem::ViewState>& view_state,
    ScrollRestorationType scroll_restoration) {
  if (view_state) {
    RestoreScrollPosition(load_type, *view_state, scroll_restoration);
  }
  // It scrolls to the fragment whether or not that changed, since the document
  // may have scrolled since the previous navigation.
  ProcessFragment(url, load_type, /*is_same_document_navigation=*/true);
}

void NavigationScroll::ScrollToStart() {
  if (ScrollableArea* const area = ViewportArea(*document_)) {
    area->SetProgrammaticScrollOffset(ScrollOffset(), ScrollBehavior::kAuto);
  }
}

HistoryItem* NavigationScroll::ItemToSave() const {
  Window* const window = document_->DefaultView();
  // Shouldn't clobber anything if we might still restore later.
  return window && document_->IsCurrentDocumentOfItsWindow() &&
                 (!NeedsHistoryItemRestore(document_->LoadType()) ||
                  was_scrolled_by_user_)
             ? window->MutableCurrentHistoryItem()
             : nullptr;
}

void NavigationScroll::SaveScrollState() {
  HistoryItem* const item = ItemToSave();
  if (!item) {
    return;
  }
  // For performance reasons, we don't save scroll anchors as often as we save
  // scroll offsets. In order to avoid keeping around a stale anchor, we clear
  // it when the saved scroll offset changes.
  const ScrollableArea* const area = ViewportArea(*document_);
  item->view_state =
      HistoryItem::ViewState(area ? area->GetScrollOffset() : ScrollOffset());
  if (NavigationClient* const client =
          document_->DefaultView()->GetNavigationClient()) {
    client->DidSaveScrollState(*item);
  }
}

void NavigationScroll::SaveScrollAnchor() {
  const FrameScrolling* const frame_scrolling =
      document_->ExistingFrameScrolling();
  if (!ItemToSave() || !ViewportArea(*document_) || !frame_scrolling ||
      !frame_scrolling->HasScrolled()) {
    return;
  }
  if (ViewportArea(*document_)->GetScrollOffset().IsZero()) {
    // No frame has had to lay the document out since it came back there.
    document_->UpdateStyleAndLayout();
  }
  HistoryItem* const item = ItemToSave();
  ScrollableArea* const area = ViewportArea(*document_);
  if (!item || !item->view_state || !area) {
    return;
  }
  const SerializedAnchor anchor =
      area->EnsureScrollAnchor().GetSerializedAnchor();
  if (!anchor.IsValid()) {
    return;
  }
  item->view_state->anchor_selector = anchor.selector;
  item->view_state->anchor_offset = anchor.offset;
  if (NavigationClient* const client =
          document_->DefaultView()->GetNavigationClient()) {
    client->DidSaveScrollState(*item);
  }
}

void NavigationScroll::DidScroll(bool is_viewport, ScrollType type) {
  if (is_viewport) {
    SaveScrollState();
    if (type == ScrollType::kCompositor || type == ScrollType::kUser) {
      was_scrolled_by_user_ = true;
    }
  }
  if (fragment_anchor_) {
    fragment_anchor_->DidScroll(type);
  }
}

void NavigationScroll::ApplyScrollRestorationLogic() {
  // A scroll lays out the frames around this one, whose layouts may come back
  // here.
  if (applying_scroll_restoration_logic_) {
    return;
  }
  const base::AutoReset<bool> applying(&applying_scroll_restoration_logic_,
                                       true);
  LayoutView* const view = document_->GetLayoutView();
  const PhysicalSize viewport_size =
      view ? view->InitialContainingBlockSize() : PhysicalSize();
  // LocalFrameView::FrameRectsChanged().
  if (viewport_size_ && *viewport_size_ != viewport_size) {
    RestoreScrollPosition();
  }
  viewport_size_ = viewport_size;

  if (fragment_anchor_ && !fragment_anchor_->Invoke()) {
    fragment_anchor_ = nullptr;
  }

  // If we're restoring a scroll position from history, that takes precedence
  // over scrolling to the anchor in the URL.
  const bool is_loading = IsFrameLoading();
  if (is_loading && !NeedsHistoryItemRestore(document_->LoadType())) {
    return;
  }
  const Window* const window = document_->DefaultView();
  const HistoryItem* const item =
      window ? window->CurrentHistoryItem() : nullptr;
  if (!item || !item->view_state || !HasPendingHistoryRestoreScrollOffset()) {
    return;
  }

  // This tries to balance:
  // 1. restoring as soon as possible.
  // 2. not overriding the user's scroll.
  // 3. detecting clamping to avoid repeatedly popping the scroll position down
  //    as the page height increases.
  // 4. ignoring clamp detection if the scroll offset is not being restored, or
  //    if the load is complete.
  const auto can_restore_without_clamping = [&] {
    const ScrollOffset& offset = item->view_state->scroll_offset;
    return offset.IsZero() ||
           (view &&
            view->EnsureScrollableArea().ClampScrollOffset(offset) == offset);
  };
  if (was_scrolled_by_user_ ||
      (is_loading &&
       item->scroll_restoration != ScrollRestorationType::kManual &&
       !can_restore_without_clamping())) {
    return;
  }
  const std::optional<HistoryItem::ViewState> view_state =
      std::exchange(pending_view_state_, std::nullopt);
  if (view_state && view &&
      (view->GetScrollableArea() || !IsAtStart(*view_state))) {
    // ApplyPendingHistoryRestoreScrollOffset().
    ScrollableArea& area = view->EnsureScrollableArea();
    if (!area.RestoreScrollAnchor(SerializedAnchor(
            view_state->anchor_selector, view_state->anchor_offset))) {
      area.SetProgrammaticScrollOffset(view_state->scroll_offset,
                                       ScrollBehavior::kAuto);
    }
  }
  visual_viewport_is_pending_ = false;
  did_restore_from_history_ = true;
}

void NavigationScroll::RestoreScrollPosition(
    FrameLoadType load_type,
    const HistoryItem::ViewState& view_state,
    ScrollRestorationType scroll_restoration) {
  const Window* const window = document_->DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame || document_->IsInitialEmptyDocument() ||
      !NeedsHistoryItemRestore(load_type)) {
    return;
  }
  const FrameScrolling* const frame_scrolling =
      document_->ExistingFrameScrolling();
  const bool may_be_scrolled =
      fragment_anchor_ || GURL(document_->UrlForBinding()).has_ref() ||
      (frame_scrolling && (frame_scrolling->HasScrolled() ||
                           frame_scrolling->HasAnimatingScrollableAreas()));
  if (IsAtStart(view_state) && !may_be_scrolled) {
    // The next layout would find the viewport there, so none has to come for
    // this.
    did_restore_from_history_ = true;
    return;
  }
  if (scroll_restoration != ScrollRestorationType::kManual) {
    pending_view_state_ = view_state;
  }
  visual_viewport_is_pending_ = !frame->Parent();
  ScheduleAnimation();
}

void NavigationScroll::ProcessFragment(const GURL& url,
                                       FrameLoadType load_type,
                                       bool is_same_document_navigation) {
  const Window* const window = document_->DefaultView();
  const HistoryItem* const item =
      window ? window->CurrentHistoryItem() : nullptr;
  // Pages can opt-in to manual scroll restoration so the page will handle
  // restoring the past scroll offset during a history navigation. In these
  // cases we assume the scroll was restored from history (by the page).
  const bool is_history_navigation = load_type == FrameLoadType::kBackForward;
  const bool uses_manual_scroll_restoration =
      is_history_navigation && item &&
      item->scroll_restoration == ScrollRestorationType::kManual;
  // We should avoid scrolling the fragment if it would clobber a history
  // restored scroll state but still allow it on same document navigations
  // after.
  const bool should_scroll =
      (is_same_document_navigation && !is_history_navigation) ||
      !(did_restore_from_history_ || uses_manual_scroll_restoration);

  // LocalFrameView::ProcessUrlFragment(). An anchor that is there already stays
  // if there is no new one.
  if (ElementFragmentAnchor* const anchor =
          document_->TryCreateFragmentAnchor(url, should_scroll)) {
    fragment_anchor_ = anchor;
    anchor->Installed();
    ScheduleAnimation();
  }
}

bool NavigationScroll::IsFrameLoading() const {
  Window* const window = document_->DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  return frame && (frame->IsLoading() || !document_->SentDidFinishLoad() ||
                   window->Navigation()->HoldsProgress());
}

void NavigationScroll::ScheduleAnimation() {
  if (AwaitsLayout()) {
    document_->RequestLayoutInFrame(LayoutReason::kNavigationScroll);
  }
}

}  // namespace mitto
