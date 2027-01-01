// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2012 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2006, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2008 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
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
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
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
// What a hit test found: the innermost node, the element around it and the
// point in it, and for a list-based test the nodes in the order they were hit.
// A result lives as long as the hit test and the read that asked for it, so
// it holds its nodes plainly, which the document keeps. There are no
// scrollbars, links or images in it: nothing that asks for them is here.
// GetPosition() gives the place of a caret at the point, which the layout
// object hit finds (position_for_point.h).
//
// Upstream: third_party/blink/renderer/core/layout/hit_test_result.h
// Upstream: third_party/blink/renderer/core/layout/hit_test_result.cc
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.cc
// Upstream: third_party/blink/renderer/core/dom/first_letter_pseudo_element.cc
// Upstream: third_party/blink/renderer/core/layout/forms/layout_text_control.cc

#ifndef MITTO_LAYOUT_HIT_TEST_RESULT_H_
#define MITTO_LAYOUT_HIT_TEST_RESULT_H_

#include <vector>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/position.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Element;
class HTMLAreaElement;
class Node;
class PhysicalBoxFragment;

class HitTestResult {
  CPPGC_STACK_ALLOCATED();

 public:
  // In the order the nodes were added, each once.
  using NodeSet = HeapValueVector<cppgc::Member<Node>>;

  HitTestResult(const HitTestRequest&, const HitTestLocation&);
  HitTestResult(const HitTestResult&);
  ~HitTestResult();
  HitTestResult& operator=(const HitTestResult&);

  // For point-based hit tests, these accessors provide information about the
  // node under the point.
  Node* InnerNode() const { return inner_node_; }
  Node* InnerPossiblyPseudoNode() const { return inner_possibly_pseudo_node_; }
  Element* InnerElement() const { return inner_element_; }
  // Returns the hit-testable pseudo-element (::before, ::after, ::marker,
  // ::backdrop) if one was hit, otherwise falls back to InnerElement().
  Element* InnerPossiblyPseudoElement() const;

  // The position of a caret at the point in the node hit, or null. The style
  // and layout of its document are up to date.
  PositionWithAffinity GetPosition() const;

  // The hit-tested point in the coordinates of the innerNode frame, the frame
  // containing innerNode.
  const PhysicalOffset& PointInInnerNodeFrame() const {
    return point_in_inner_node_frame_;
  }
  void SetPointInInnerNodeFrame(const PhysicalOffset& point) {
    point_in_inner_node_frame_ = point;
  }
  gfx::Point RoundedPointInInnerNodeFrame() const {
    return ToRoundedPoint(PointInInnerNodeFrame());
  }

  // The hit-tested point in the coordinates of the
  // |inner_possibly_pseudo_node_|.
  const PhysicalOffset& LocalPoint() const { return local_point_; }
  void SetNodeAndPosition(Node* node, const PhysicalOffset& p) {
    local_point_ = p;
    SetInnerNode(node);
  }
  // `position` is in the fragment.
  void SetNodeAndPosition(Node*,
                          const PhysicalBoxFragment*,
                          const PhysicalOffset& position);

  const HitTestRequest& GetHitTestRequest() const { return hit_test_request_; }

  void SetInnerNode(Node*);

  ListBasedHitTestBehavior AddNodeToListBasedTestResult(
      Node*,
      const HitTestLocation&,
      const PhysicalRect& = PhysicalRect());
  ListBasedHitTestBehavior AddNodeToListBasedTestResult(Node*,
                                                        const HitTestLocation&,
                                                        const gfx::QuadF& quad);
  // The same where the node's boxes are `region`, the union of the rects, as
  // a cc::Region of them is.
  ListBasedHitTestBehavior AddNodeToListBasedTestResult(
      Node*,
      const HitTestLocation&,
      const std::vector<gfx::Rect>& region);
  void Append(const HitTestResult&);

  bool HasListBasedResult() const {
    return GetHitTestRequest().ListBased() && InnerNode();
  }
  const NodeSet& ListBasedTestResult() const { return list_based_test_result_; }

 private:
  // The area of its map that the point is in, where the node hit is an image
  // that has one, or null.
  HTMLAreaElement* ImageAreaForImage() const;

  // Whether a hit of a node that covers the location stops the test, and if
  // not, how it goes on.
  struct ListBasedBehavior {
    bool should_check_containment;
    ListBasedHitTestBehavior behavior;
  };
  ListBasedBehavior AddNodeToListBasedTestResultInternal(Node* node);
  // Adds `node` at the end of the list, unless it is there.
  void AddToList(Node* node);

  HitTestRequest hit_test_request_;

  Node* inner_node_ = nullptr;
  Element* inner_element_ = nullptr;
  Node* inner_possibly_pseudo_node_ = nullptr;
  // FIXME: Nothing changes this to a value different from m_hitTestLocation!
  // The hit-tested point in innerNode frame coordinates.
  PhysicalOffset point_in_inner_node_frame_;
  // A point in the local coordinate space of |inner_possibly_pseudo_node_|'s
  // layoutObject, or its containing block when it is an inline object. Allows
  // us to efficiently determine where inside the layoutObject we hit on
  // subsequent operations.
  PhysicalOffset local_point_;

  // Blink's linked hash set: the nodes in their order, and which they are.
  NodeSet list_based_test_result_;
  absl::flat_hash_set<const Node*> listed_nodes_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_HIT_TEST_RESULT_H_
