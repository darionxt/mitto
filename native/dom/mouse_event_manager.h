// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2001 Tobias Anton (anton@stud.fbi.fh-darmstadt.de)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
// The mouse events of a document, and the element that they know to be under
// the mouse.
//
// Upstream: third_party/blink/renderer/core/input/mouse_event_manager.h
// Upstream: third_party/blink/renderer/core/input/mouse_event_manager.cc
// Upstream: third_party/blink/renderer/core/events/mouse_event.cc

#ifndef MITTO_DOM_MOUSE_EVENT_MANAGER_H_
#define MITTO_DOM_MOUSE_EVENT_MANAGER_H_

#include <string_view>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/web_input_event.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class Node;
class PseudoElement;
class Window;
struct WebMouseEvent;

// The element that a pointer was last over, or, once that is gone from the
// document, the nearest one that is left of those that held it, as Blink's
// managers keep it for BoundaryEventDispatchTracksNodeRemoval.
class ElementUnderPointer {
 public:
  ElementUnderPointer();
  ElementUnderPointer(const ElementUnderPointer&) = delete;
  ElementUnderPointer& operator=(const ElementUnderPointer&) = delete;
  ~ElementUnderPointer();

  void Trace(cppgc::Visitor* visitor) const;

  Element* Get() const { return element_.Get(); }
  // Whether the element that the pointer was over is gone.
  bool IsOriginalRemoved() const { return is_original_removed_; }
  void Set(Element* element);

  // HandleRemoveSubtree() and HandlePseudoElementRemoval().
  void NodeWillBeRemoved(Node& node);
  void PseudoElementWillBeRemoved(PseudoElement& pseudo_element,
                                  Element& parent);

 private:
  cppgc::Member<Element> element_;
  bool is_original_removed_ = false;
};

class MouseEventManager final
    : public cppgc::GarbageCollected<MouseEventManager> {
 public:
  explicit MouseEventManager(Document& document);
  MouseEventManager(const MouseEventManager&) = delete;
  MouseEventManager& operator=(const MouseEventManager&) = delete;
  ~MouseEventManager();

  void Trace(cppgc::Visitor* visitor) const;

  // `type` at `target`, unless that is null, or, with `check_for_listener`, has
  // no listener for it itself. The event's movement counts from
  // `last_position` on the screen, or is 0 without one.
  WebInputEventResult DispatchMouseEvent(Node* target,
                                         std::u16string_view type,
                                         const WebMouseEvent& mouse_event,
                                         const gfx::PointF* last_position,
                                         Node* related_target,
                                         bool check_for_listener = false);

  // Fires the events of the elements that the mouse leaves and enters.
  void SetElementUnderMouse(Element* target, const WebMouseEvent& mouse_event);
  Element* GetElementUnderMouse() const { return element_under_mouse_.Get(); }

  void NodeWillBeRemoved(Node& node);
  void PseudoElementWillBeRemoved(PseudoElement& pseudo_element,
                                  Element& parent);

  // MouseEvent::SetCoordinatesFromWebPointerProperties(): the place of
  // `mouse_event` in the viewport of `window` and on the screen, in CSS pixels.
  static void SetCoordinates(const WebMouseEvent& mouse_event,
                             const Window* window,
                             bindings::MouseEventInit& init);

 private:
  const cppgc::Member<Document> document_;
  ElementUnderPointer element_under_mouse_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MOUSE_EVENT_MANAGER_H_
