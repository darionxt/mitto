// Copyright (C) 2017 Google Inc. All rights reserved.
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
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
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Scroll anchoring: keeps what shows of a scrolled box where it is while a
// layout moves it, as content comes or goes before it.
// https://drafts.csswg.org/css-scroll-anchoring-1/
//
// The anchor is the first box or text in tree order, at any depth, that shows
// in the scroller whole, or else the deepest of those that show in part. It is
// found as the first layout after a scroll begins, by where the last layout had
// everything, and stays until something else scrolls. The layout then ends with
// a scroll by as much as the anchor moved along the block axis.
//
// Known Gap: no find-in-page match comes first, as a Page has no user to look
// for one, and `content-visibility: auto` is as `visible`, so no anchor waits
// for its layout.
//
// Upstream: third_party/blink/public/platform/web_scroll_anchor_data.h
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_object.cc
// Upstream: third_party/blink/renderer/core/layout/scroll_anchor.cc
// Upstream: third_party/blink/renderer/core/layout/scroll_anchor.h

#ifndef MITTO_LAYOUT_SCROLL_ANCHOR_H_
#define MITTO_LAYOUT_SCROLL_ANCHOR_H_

#include <string>

#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/scrollable_area.h"
#include "ui/gfx/geometry/vector2d.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutBox;
class LayoutObject;

// What a session history entry keeps of an anchor, for a later document.
struct SerializedAnchor {
  SerializedAnchor();
  SerializedAnchor(std::u16string selector, const ScrollOffset& offset);
  SerializedAnchor(const SerializedAnchor&);
  SerializedAnchor& operator=(const SerializedAnchor&);
  ~SerializedAnchor();

  bool IsValid() const { return !selector.empty(); }

  // Used to locate an element previously used as a scroll anchor. Empty for
  // none.
  std::u16string selector;
  // Used to restore the previous offset of the element within its scroller, in
  // whole pixels. Along the block axis it counts in the flow's direction.
  ScrollOffset offset;
};

class ScrollAnchor final : public cppgc::GarbageCollected<ScrollAnchor> {
 public:
  explicit ScrollAnchor(ScrollableArea& scroller);
  ScrollAnchor(const ScrollAnchor&) = delete;
  ScrollAnchor& operator=(const ScrollAnchor&) = delete;
  ~ScrollAnchor();

  void Trace(cppgc::Visitor* visitor) const;

  // Finds another anchor at the next layout, and has each scroller that the
  // anchor is in do the same, those around this one included.
  void Clear();

  // LayoutObject::NotifyPriorityScrollAnchorStatusChanged(): each scroller that
  // `object` is in finds another anchor at the next layout.
  static void ClearAnchorsAround(const LayoutObject& object);

  // The box or text that is the anchor, or null.
  LayoutObject* AnchorObject() const;

  // Finds another anchor at the next layout.
  void ClearSelf();

  // The scroller is about to be laid out. Finds an anchor if there is none, and
  // keeps where it is.
  void NotifyBeforeLayout();
  // The layout is done: scrolls by as much as the anchor has moved.
  void Adjust();
  // The scroller goes elsewhere after this layout.
  void CancelAdjustment() { queued_ = false; }

  // While a command of an editor changes what is in the scroller, nothing
  // scrolls for it.
  void BeginSuppressAdjustment();
  void EndSuppressAdjustment();

  // Scrolls to the element that `serialized_anchor` names, as far from it as it
  // says, and has the anchor there. Returns false if there is none, and nothing
  // has scrolled then.
  bool RestoreAnchor(const SerializedAnchor& serialized_anchor);
  // The anchor, which this finds if there is none. An invalid one if nothing
  // shows, or if no selector finds what does.
  SerializedAnchor GetSerializedAnchor();

 private:
  // Which corner of the anchor counts: that at the block start.
  enum class Corner { kTopLeft, kBottomLeft, kTopRight };

  enum class WalkStatus { kSkip, kConstrain, kContinue, kReturn };

  static bool IsViable(WalkStatus status) {
    return status == WalkStatus::kConstrain || status == WalkStatus::kReturn;
  }

  LayoutBox& ScrollerBox() const;
  Corner CornerToAnchor() const;
  // Where the corner of `object` is from the scroller's block start.
  LogicalOffset ComputeRelativeOffset(const LayoutObject& object) const;

  void FindAnchor();
  // Search for an anchor inside the specified object. The result is stored in
  // anchor_object_. The status returned indicates whether it found something
  // viable or not, in which case we may stop searching. Note that if kConstrain
  // is returned, which is generally considered viable, we may need to take an
  // additional look for OOFs inside enclosing fragmentation contexts. OOFs are
  // direct children of fragmentainers, rather than being a child of their
  // actual containing block.
  WalkStatus FindAnchorRecursive(LayoutObject& candidate);
  WalkStatus FindAnchorInOOFs(LayoutObject& candidate);
  // The focused element comes first if a user can type there.
  bool FindAnchorInPriorityCandidates();

  WalkStatus Examine(const LayoutObject& candidate) const;
  // Examines a given priority candidate. Note that this is similar to Examine()
  // but it also checks that the given object is a descendant of the scroller
  // and that there is no object that has overflow-anchor: none between the
  // given object and the scroller.
  WalkStatus ExaminePriorityCandidate(const LayoutObject& candidate) const;

  bool ComputeScrollAnchorDisablingStyleChanged() const;
  gfx::Vector2d ComputeAdjustment() const;

  const cppgc::Member<ScrollableArea> scroller_;
  cppgc::WeakMember<LayoutObject> anchor_object_;
  // The selector that finds the anchor, once something asked for it.
  std::u16string saved_selector_;
  // Where the anchor was as it was found.
  LogicalOffset saved_relative_offset_;
  // Whether the anchor is a box with `content-visibility: auto` that shows its
  // contents, but had yet to lay them out as it was found.
  bool anchor_is_cv_auto_without_layout_ = false;
  // We suppress scroll anchoring after a style change on the anchor node or
  // one of its ancestors, if that change might have caused the node to move.
  // This bit tracks whether we have had a scroll-anchor-disabling style
  // change since the last layout.  It is recomputed in NotifyBeforeLayout(),
  // and used to suppress adjustment in Adjust().
  bool scroll_anchor_disabling_style_changed_ = false;
  // Whether Adjust() is to come.
  bool queued_ = false;
  int suppress_adjustment_count_ = 0;
};

// Suppresses scroll anchoring adjustments on the given scroller while the scope
// is active. Does nothing for null, and for one that has not scrolled.
class SuppressScrollAnchorScope {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit SuppressScrollAnchorScope(ScrollableArea* scroller);
  SuppressScrollAnchorScope(const SuppressScrollAnchorScope&) = delete;
  SuppressScrollAnchorScope& operator=(const SuppressScrollAnchorScope&) =
      delete;
  ~SuppressScrollAnchorScope();

 private:
  ScrollAnchor* const anchor_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SCROLL_ANCHOR_H_
