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
// Where a navigation scrolls a document to: to what the fragment of its URL
// indicates, or, for a traversal of the session history and a reload, to where
// the entry's viewport was. A layout has to come first, so what is asked for
// here waits for one, and an offset that the content does not reach yet waits
// on while the document loads.
//
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc
// Upstream: third_party/blink/renderer/core/frame/root_frame_viewport.cc
// Upstream: third_party/blink/renderer/core/loader/document_loader.h
// Upstream: third_party/blink/renderer/core/loader/frame_loader.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.cc
// Upstream: third_party/blink/renderer/core/paint/paint_layer_scrollable_area.h

#ifndef MITTO_DOM_NAVIGATION_SCROLL_H_
#define MITTO_DOM_NAVIGATION_SCROLL_H_

#include <optional>

#include "mitto/dom/element_fragment_anchor.h"
#include "mitto/dom/frame_loader.h"
#include "mitto/dom/history_item.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/scrollable_area.h"
#include "mitto/style/computed_style_constants.h"
#include "url/gurl.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;

class NavigationScroll final
    : public cppgc::GarbageCollected<NavigationScroll> {
 public:
  explicit NavigationScroll(Document& document);
  NavigationScroll(const NavigationScroll&) = delete;
  NavigationScroll& operator=(const NavigationScroll&) = delete;
  ~NavigationScroll();

  void Trace(cppgc::Visitor* visitor) const;

  // FrameLoader::RestoreScrollPositionAndViewState(), as the navigation that
  // loads the document commits: the next layouts scroll to the offset that the
  // window's entry has, if the navigation is one that comes back to it.
  void RestoreScrollPosition();
  // FrameLoader::DidFinishNavigation(), while the document still has the load
  // type of its navigation.
  void DidFinishLoading();
  // FrameLoader::ProcessFragment() for the document that has been parsed, whose
  // URL `url` is.
  void ProcessFragmentOfNewDocument(const GURL& url);
  // FrameLoader::ProcessScrollForSameDocumentNavigation(), after the events of
  // the navigation: `view_state` and `scroll_restoration` are those of the
  // entry that it goes back to, if it does.
  void ProcessScrollForSameDocumentNavigation(
      const GURL& url,
      FrameLoadType load_type,
      const std::optional<HistoryItem::ViewState>& view_state,
      ScrollRestorationType scroll_restoration);
  // The viewport goes to its start, as the page's style has it scroll.
  void ScrollToStart();
  // FrameLoader::SaveScrollState(): the window's entry keeps where the viewport
  // is, but not while the document may still go where the entry says.
  void SaveScrollState();
  // The document goes: the entry keeps what shows of it too, by which a later
  // document of the entry scrolls to the same place, whatever comes before it
  // there. Blink keeps that of every document. Here one whose viewport nothing
  // has scrolled keeps none, as it may have had no layout yet.
  void SaveScrollAnchor();
  // A navigation within the document counts none of the user's scrolls before
  // it.
  void ForgetScrollsByUser() { was_scrolled_by_user_ = false; }
  // The user acts on the selection, which shows from now on. That counts as
  // the user's scroll even where nothing has to scroll for it.
  void DidRevealSelection() { was_scrolled_by_user_ = true; }

  // The viewport, if `is_viewport`, or another box has scrolled.
  void DidScroll(bool is_viewport, ScrollType type);
  // Whether the next layout may scroll.
  bool AwaitsLayout() const {
    return fragment_anchor_ ||
           (HasPendingHistoryRestoreScrollOffset() && !was_scrolled_by_user_);
  }
  // Document::ApplyScrollRestorationLogic(), at the end of a layout.
  void ApplyScrollRestorationLogic();

 private:
  // The window's entry, or null if it is to keep what it has.
  HistoryItem* ItemToSave() const;
  void RestoreScrollPosition(FrameLoadType load_type,
                             const HistoryItem::ViewState& view_state,
                             ScrollRestorationType scroll_restoration);
  void ProcessFragment(const GURL& url,
                       FrameLoadType load_type,
                       bool is_same_document_navigation);
  bool HasPendingHistoryRestoreScrollOffset() const {
    return pending_view_state_ || visual_viewport_is_pending_;
  }
  bool IsFrameLoading() const;
  // Has the next frame lay the document out, if that may scroll it.
  void ScheduleAnimation();

  const cppgc::Member<Document> document_;
  cppgc::Member<ElementFragmentAnchor> fragment_anchor_;
  // Where the layout viewport is to go.
  std::optional<HistoryItem::ViewState> pending_view_state_;
  // Whether the visual viewport waits too, which only the top-level frame has.
  // It waits even under a scrollRestoration of `manual`, and then goes nowhere.
  bool visual_viewport_is_pending_ = false;
  // The size of the viewport at the last layout.
  std::optional<PhysicalSize> viewport_size_;
  // DocumentLoader::InitialScrollState. What the compositor scrolls counts as
  // the user's.
  bool was_scrolled_by_user_ = false;
  bool did_restore_from_history_ = false;
  bool applying_scroll_restoration_logic_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_NAVIGATION_SCROLL_H_
