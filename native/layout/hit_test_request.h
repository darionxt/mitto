// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2009 Torch Mobile Inc. http://www.torchmobile.com/
// Copyright (C) 2012 Nokia Corporation and/or its subsidiary(-ies)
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
// What a hit test asks for: Blink's request types, of which a script's reads
// use the read-only, list-based and penetrating ones. There is no callback for
// each hit node and no stop layer, which nothing here asks for.
//
// Upstream: third_party/blink/renderer/core/layout/hit_test_request.h

#ifndef MITTO_LAYOUT_HIT_TEST_REQUEST_H_
#define MITTO_LAYOUT_HIT_TEST_REQUEST_H_

#include "base/check.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class InkOverflow;
class LayoutObject;
class PaintProperties;

// List-based hit test testing can continue even after a hit has been found.
// This is used to support fuzzy matching with rect-based hit tests as well as
// penetrating tests which collect all nodes (see:
// HitTestRequest::RequestType).
enum ListBasedHitTestBehavior { kContinueHitTesting, kStopHitTesting };

class HitTestRequest {
  CPPGC_STACK_ALLOCATED();

 public:
  enum RequestType {
    kReadOnly = 1 << 1,
    kActive = 1 << 2,
    kMove = 1 << 3,
    kRelease = 1 << 4,
    kIgnoreClipping = 1 << 5,
    kSVGClipContent = 1 << 6,
    kTouchEvent = 1 << 7,
    kAllowChildFrameContent = 1 << 8,
    kChildFrameHitTest = 1 << 9,
    kIgnorePointerEventsNone = 1 << 10,
    // Collect a list of nodes instead of just one.
    // (This is for elementsFromPoint and rect-based tests).
    kListBased = 1 << 11,
    // When using list-based testing, this flag causes us to continue hit
    // testing after a hit has been found.
    kPenetratingList = 1 << 12,
    kAvoidCache = 1 << 13,
    kIgnoreZeroOpacityObjects = 1 << 14,
    kHitTestVisualOverflow = 1 << 15,
  };

  typedef unsigned HitTestRequestType;

  explicit HitTestRequest(HitTestRequestType request_type,
                          const LayoutObject* stop_node = nullptr)
      : HitTestRequest(request_type, stop_node, nullptr, nullptr) {
    DCHECK(!(request_type & kHitTestVisualOverflow));
  }
  // For kHitTestVisualOverflow, which hits a box where it paints, within the
  // clips that Blink's paint properties have. Both live as long as the request
  // and its copies.
  HitTestRequest(HitTestRequestType request_type,
                 const LayoutObject* stop_node,
                 InkOverflow& ink_overflow,
                 PaintProperties& paint_properties)
      : HitTestRequest(request_type,
                       stop_node,
                       &ink_overflow,
                       &paint_properties) {
    DCHECK(request_type & kHitTestVisualOverflow);
  }

  bool ReadOnly() const { return request_type_ & kReadOnly; }
  bool Active() const { return request_type_ & kActive; }
  bool Move() const { return request_type_ & kMove; }
  bool Release() const { return request_type_ & kRelease; }
  bool IgnoreClipping() const { return request_type_ & kIgnoreClipping; }
  bool SvgClipContent() const { return request_type_ & kSVGClipContent; }
  bool TouchEvent() const { return request_type_ & kTouchEvent; }
  bool AllowsChildFrameContent() const {
    return request_type_ & kAllowChildFrameContent;
  }
  bool IsChildFrameHitTest() const {
    return request_type_ & kChildFrameHitTest;
  }
  // Returns true if this request is used for occlusion.
  bool IsHitTestVisualOverflow() const {
    return request_type_ & kHitTestVisualOverflow;
  }
  InkOverflow& GetInkOverflow() const {
    DCHECK(IsHitTestVisualOverflow());
    return *ink_overflow_;
  }
  PaintProperties& GetPaintProperties() const {
    DCHECK(IsHitTestVisualOverflow());
    return *paint_properties_;
  }
  bool IgnoreZeroOpacityObjects() const {
    return request_type_ & kIgnoreZeroOpacityObjects;
  }
  bool IgnorePointerEventsNone() const {
    return request_type_ & kIgnorePointerEventsNone;
  }
  bool ListBased() const { return request_type_ & kListBased; }
  bool PenetratingList() const { return request_type_ & kPenetratingList; }
  bool AvoidCache() const { return request_type_ & kAvoidCache; }

  // Convenience functions
  bool TouchMove() const { return Move() && TouchEvent(); }

  HitTestRequestType GetType() const { return request_type_; }
  const LayoutObject* GetStopNode() const { return stop_node_; }

 private:
  HitTestRequest(HitTestRequestType request_type,
                 const LayoutObject* stop_node,
                 InkOverflow* ink_overflow,
                 PaintProperties* paint_properties)
      : request_type_(request_type),
        stop_node_(stop_node),
        ink_overflow_(ink_overflow),
        paint_properties_(paint_properties) {
    // Penetrating lists should also be list-based.
    DCHECK(!(request_type & kPenetratingList) || (request_type & kListBased));
  }

  HitTestRequestType request_type_;
  // If non-null, do not hit test the children of this object.
  const LayoutObject* stop_node_;
  InkOverflow* ink_overflow_;
  PaintProperties* paint_properties_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_HIT_TEST_REQUEST_H_
