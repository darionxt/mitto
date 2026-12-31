// Copyright 2019 The Chromium Authors
// Copyright 2020 The Chromium Authors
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
// The elements of a document that skip their contents while nobody sees them,
// or that remember a size: what tells each of them where it is, and that the
// focus, the selection or an element of the top layer has come into it or left
// it. A document whose CSS names neither has none.
//
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_document_state.h
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_document_state.cc
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_utilities.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc
// Upstream: third_party/blink/renderer/core/frame/local_frame_view.cc

#ifndef MITTO_DOM_DISPLAY_LOCK_DOCUMENT_STATE_H_
#define MITTO_DOM_DISPLAY_LOCK_DOCUMENT_STATE_H_

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace cppgc {
class Visitor;
}  // namespace cppgc

namespace mitto {

class DisplayLockContext;
class Document;
class Element;
class FramePlaces;
class ResizeObserver;

class DisplayLockDocumentState final
    : public cppgc::GarbageCollected<DisplayLockDocumentState> {
 public:
  explicit DisplayLockDocumentState(Document& document);
  DisplayLockDocumentState(const DisplayLockDocumentState&) = delete;
  DisplayLockDocumentState& operator=(const DisplayLockDocumentState&) = delete;
  ~DisplayLockDocumentState();

  void Trace(cppgc::Visitor* visitor) const;

  // A context is in the state of the document that its element is in.
  void AddDisplayLockContext(DisplayLockContext& context);
  void RemoveDisplayLockContext(DisplayLockContext& context);

  // Whether the place of some element in the viewport counts.
  bool IsObservingViewport() const;
  // Has the next look at the viewport tell a context that began to observe it.
  void DidStartObservingViewport();

  // LocalFrameView::RunPostLayoutIntersectionObserverSteps(), once the boxes of
  // the documents of `states` are up to date: finds the elements that have come
  // near the viewport or left it. One that is looked at for the first time
  // shows its contents at once if they are near, and then this returns true, as
  // the frame has to be laid out again. The others wait for the next frame.
  static bool RunPostLayoutIntersectionObserverSteps(
      const HeapValueVector<cppgc::Member<DisplayLockDocumentState>>& states);
  // At the start of the lifecycle of each frame: what the last one found
  // counts now.
  void WillStartLifecycleUpdate();
  // Once a frame has laid out: whether something is still placed by what is in
  // an element.
  void DidFinishLayout();
  // At the end of the lifecycle: has the next frame come if an element waits
  // for its WillStartLifecycleUpdate().
  void RequestFrameIfNeeded();
  // After any layout of the document.
  void DidLayout();

  // DisplayLockUtilities::IsDisplayLockedPreventingPaint(): whether `element`
  // is in the contents that another one skips or hides, by what is known now.
  // An update of the styles may have to follow yet.
  static bool IsInSkippedContents(Element& element);

  // The styles of all elements are up to date, and those without one here have
  // lost it.
  void DidUpdateStyles();

  // Document::ObserveForIntrinsicSize(): each frame notes the size of
  // `element`, which has to be told apart from a page's own observers.
  void ObserveForIntrinsicSize(Element& element);
  void UnobserveForIntrinsicSize(Element& element);
  // An element that is out of the document for a frame forgets its size.
  void NotifyElementWithRememberedSizeDisconnected(Element& element);
  void ForgetSizesOfDisconnectedElements();

  // DisplayLockUtilities::ElementLostFocus() and ElementGainedFocus().
  void ElementLostFocus(Element& element);
  void ElementGainedFocus(Element& element);
  // FrameSelection::NotifyDisplayLockForSelectionChange(). The old one may be
  // one of nodes that have left the document.
  void SelectionChanged(const SelectionInDomTree& old_selection,
                        const SelectionInDomTree& new_selection);
  void ElementAddedToTopLayer(Element& element);
  void ElementRemovedFromTopLayer();
  // NotifyViewTransitionPseudoTreeChanged(): others take part in the view
  // transition of the document.
  void DidChangeViewTransitionElements();

  // ToEphemeralRangeInFlatTree() of the range of `selection`.
  static EphemeralRangeInFlatTree RangeInFlatTree(
      const SelectionInDomTree& selection);

  // Element::ActivateDisplayLockIfNeeded(): something scrolls to `element`,
  // clicks it or wants its text, so the elements that it is in, and the
  // element itself, show their contents for a while.
  void ActivateDisplayLocksAround(Element& element);

  // LayoutBox::NotifyContainingDisplayLocksForAnchorPositioning(): the layout
  // has placed `positioned`, which goes by anchors that are in
  // `elements_with_lock`, each once. Only those and the ones of the last layout
  // hear of it.
  void SetLocksOfAnchors(
      Element& positioned,
      const HeapValueVector<cppgc::Member<Element>>& elements_with_lock);
  // `positioned` has no box any more.
  static void ForgetLocksOfAnchors(Element& positioned);

 private:
  // What a frame found out for the next one.
  struct Notice {
    CPPGC_DISALLOW_NEW();

   public:
    Notice();
    Notice(const Notice&);
    Notice& operator=(const Notice&);
    ~Notice();

    void Trace(cppgc::Visitor* visitor) const;

    cppgc::WeakMember<DisplayLockContext> context;
    bool is_intersecting = false;
  };

  // Finds what has crossed the edge since the last look, in the order in which
  // the elements began to be observed.
  void ComputeIntersections(FramePlaces& places);
  // Tells of it, and whether a context has changed for that.
  bool DeliverIntersections();
  // Has each element around `element` that has a context know that something of
  // the top layer is in it.
  void MarkAncestorContextsHaveTopLayerElement(Element& element);
  ResizeObserver* EnsureIntrinsicSizeObserver();

  const cppgc::Member<Document> document_;
  // In the order in which they came. Weak: each element holds its own.
  WeakHeapSet<DisplayLockContext> contexts_;
  // Between ComputeIntersections() and DeliverIntersections().
  HeapValueVector<Notice> found_;
  HeapValueVector<Notice> waiting_;
  cppgc::Member<ResizeObserver> intrinsic_size_observer_;
  WeakHeapVector<Element> disconnected_elements_with_remembered_size_;
  // Whether something has been placed by what is in an element with a context.
  bool has_locks_of_anchors_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_DISPLAY_LOCK_DOCUMENT_STATE_H_
