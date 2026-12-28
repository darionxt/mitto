// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2012 Digia Plc. and/or its subsidiary(-ies)
// Copyright (C) 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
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

#include "mitto/dom/event_handler.h"

#include <algorithm>
#include <vector>

#include "base/functional/bind.h"
#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/local_caret_rect.h"
#include "mitto/dom/machine_mouse.h"
#include "mitto/dom/mouse_event_manager.h"
#include "mitto/dom/mouse_wheel_event_manager.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pointer_event_manager.h"
#include "mitto/dom/position.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/selection_controller.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_embedded_content.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

// FrameTree::IsDescendantOf().
bool IsDescendantOf(const Frame& frame, const Frame& ancestor) {
  for (const Frame* parent = frame.Parent(); parent;
       parent = parent->Parent()) {
    if (parent == &ancestor) {
      return true;
    }
  }
  return false;
}

bool ShouldShowContextMenuAtSelection(const FrameSelection* selection) {
  if (!selection) {
    return false;
  }
  selection->GetDocument().UpdateStyleAndLayout();
  const VisibleSelection visible_selection =
      selection->ComputeVisibleSelectionInDomTree();
  return (visible_selection.IsRange() ||
          visible_selection.RootEditableElement()) &&
         selection->SelectionHasFocus();
}

gfx::Point GetMiddleSelectionCaretOfPosition(
    const PositionInFlatTreeWithAffinity& position) {
  const LocalCaretRect local_caret_rect = LocalCaretRectOfPosition(position);
  if (local_caret_rect.IsEmpty()) {
    return gfx::Point();
  }
  const gfx::Rect rect = AbsoluteCaretBoundsOf(position);
  // In a multiline edit, rect.bottom() would end up on the next line, so
  // take the midpoint in order to use this corner point directly.
  if (local_caret_rect.layout_object->Style().IsHorizontalWritingMode()) {
    return {rect.x(), (rect.y() + rect.bottom()) / 2};
  }
  // When text is vertical, rect.right() would end up on the next line, so
  // take the midpoint in order to use this corner point directly.
  return {(rect.x() + rect.right()) / 2, rect.y()};
}

bool ContainsEvenAtEdge(const gfx::Rect& rect, const gfx::Point& point) {
  return point.x() >= rect.x() && point.x() <= rect.right() &&
         point.y() >= rect.y() && point.y() <= rect.bottom();
}

// GetFocusedElementRectForNonLocatedContextMenu(): what of `element` the
// viewport of its document shows, there. Blink cuts off what the frames around
// it hide too.
gfx::Rect FocusedElementRectForNonLocatedContextMenu(const Element& element) {
  const LayoutObject* const layout_object = element.GetLayoutObject();
  const LayoutView* const view = element.GetDocument().GetLayoutView();
  if (!layout_object || !view) {
    return gfx::Rect();
  }
  gfx::Rect rect = gfx::ToRoundedRect(AbsoluteBoundingBoxRectF(*layout_object));
  rect.Intersect(ToPixelSnappedRect(PhysicalBorderBoxRect(*view)));

  // The bounding rect of multiline elements may include points that are
  // not within the element. Intersect the clipped rect with the first
  // outline rect to ensure that the selection rect only includes visible
  // points within the focused element.
  std::vector<gfx::QuadF> quads;
  AbsoluteQuads(*layout_object, quads);
  if (quads.size() > 1) {
    rect.Intersect(gfx::ToEnclosingRect(quads[0].BoundingBox()));
  }
  return rect;
}

// Where a menu that the keyboard asks for opens in the viewport of a document
// that has `selection`, which has the focus: at a caret, at an end of a range
// that shows in `focused_element`, or in its middle.
gfx::Point ContextMenuPointAtSelection(const FrameSelection& selection,
                                       Element* focused_element) {
  // Enclose the selection rect fully between the handles. If the handles are
  // on the same line, the selection rect is empty.
  const SelectionInDomTree visible_selection =
      selection.ComputeVisibleSelectionInDomTree().AsSelection();
  const auto middle_of = [&visible_selection](const Position& position) {
    return GetMiddleSelectionCaretOfPosition(PositionInFlatTreeWithAffinity(
        ToPositionInFlatTree(position), visible_selection.affinity));
  };
  const gfx::Point start_point =
      middle_of(visible_selection.ComputeStartPosition());
  const gfx::Point end_point =
      middle_of(visible_selection.ComputeEndPosition());

  int left = std::min(start_point.x(), end_point.x());
  int top = std::min(start_point.y(), end_point.y());
  int right = std::max(start_point.x(), end_point.x());
  int bottom = std::max(start_point.y(), end_point.y());

  // Intersect the selection rect and the visible bounds of focused_element.
  if (focused_element) {
    const gfx::Rect clipped_rect =
        FocusedElementRectForNonLocatedContextMenu(*focused_element);
    left = std::max(clipped_rect.x(), left);
    top = std::max(clipped_rect.y(), top);
    right = std::min(clipped_rect.right(), right);
    bottom = std::min(clipped_rect.bottom(), bottom);
  }
  const gfx::Rect selection_rect(left, top, right - left, bottom - top);
  if (ContainsEvenAtEdge(selection_rect, start_point)) {
    return start_point;
  }
  if (ContainsEvenAtEdge(selection_rect, end_point)) {
    return end_point;
  }
  return selection_rect.CenterPoint();
}

}  // namespace

EventHandler::EventHandler(Document& document)
    : document_(&document),
      mouse_event_manager_(
          bindings::MakeGarbageCollected<MouseEventManager>(document)),
      pointer_event_manager_(
          bindings::MakeGarbageCollected<PointerEventManager>(
              document,
              *mouse_event_manager_)),
      selection_controller_(
          bindings::MakeGarbageCollected<SelectionController>(document)),
      mouse_wheel_event_manager_(
          bindings::MakeGarbageCollected<MouseWheelEventManager>(document)) {}

EventHandler::~EventHandler() = default;

void EventHandler::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(mouse_event_manager_);
  visitor->Trace(pointer_event_manager_);
  visitor->Trace(selection_controller_);
  visitor->Trace(mouse_wheel_event_manager_);
  visitor->Trace(capturing_subframe_element_);
  visitor->Trace(embedded_object_with_mouse_);
  visitor->Trace(drag_target_);
}

WebInputEventResult EventHandler::HandleQueuedMouseEvent(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events) {
  const std::vector<WebMouseEvent> predicted_events =
      event_prediction_.HandleEvents(mouse_event, coalesced_events);
  if (embedded_object_with_mouse_) {
    return HandleCapturedMouseEvent(mouse_event, coalesced_events,
                                    predicted_events);
  }
  switch (mouse_event.type) {
    case WebMouseEvent::Type::kMouseDown:
      // Take capture on a mouse down on a plugin so we can send it mouse
      // events.
      if (mouse_event.button == WebPointerProperties::Button::kLeft) {
        embedded_object_with_mouse_ = EmbeddedObjectAt(mouse_event);
        if (Frame* const frame = document_->GetFrame();
            frame && embedded_object_with_mouse_) {
          frame->Top().GetFrameWidget().SetMouseCapture(*frame, true);
        }
      }
      return HandleMousePressEvent(mouse_event);
    case WebMouseEvent::Type::kMouseUp:
      return HandleMouseReleaseEvent(mouse_event);
    case WebMouseEvent::Type::kMouseMove:
    case WebMouseEvent::Type::kMouseLeave:
      return HandleMouseMoveOrLeaveEvent(mouse_event, coalesced_events,
                                         predicted_events);
  }
}

WebInputEventResult EventHandler::HandlePointerRawUpdate(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events) {
  // Skip the pointerrawupdate for mouse capture case.
  if (embedded_object_with_mouse_) {
    return WebInputEventResult::kHandledSystem;
  }
  return pointer_event_manager_->HandleRawUpdate(mouse_event, coalesced_events);
}

Element* EventHandler::EmbeddedObjectAt(const WebMouseEvent& mouse_event) {
  Document* document = document_;
  while (true) {
    const HitTestResult result = event_handling_util::PerformMouseEventHitTest(
        *document, mouse_event.position_in_widget,
        HitTestRequest::kReadOnly | HitTestRequest::kActive);
    if (const Frame* const subframe =
            LocalSubframeOf(event_handling_util::GetTargetSubframe(result))) {
      document = event_handling_util::DocumentOf(*subframe);
      continue;
    }
    Element* const element = result.InnerElement();
    const LayoutObject* const box =
        element ? element->GetLayoutObject() : nullptr;
    return box && IsA<LayoutEmbeddedObject>(*box) ? element : nullptr;
  }
}

WebInputEventResult EventHandler::HandleCapturedMouseEvent(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events,
    const std::vector<WebMouseEvent>& predicted_events) {
  Element& element = *embedded_object_with_mouse_;
  Frame* const element_frame = element.GetDocument().GetFrame();
  std::u16string_view type;
  switch (mouse_event.type) {
    case WebMouseEvent::Type::kMouseMove:
      type = u"mousemove";
      break;
    case WebMouseEvent::Type::kMouseLeave:
      type = u"mouseout";
      break;
    case WebMouseEvent::Type::kMouseDown:
      type = u"mousedown";
      if (element_frame) {
        element_frame->NotifyUserActivation();
      }
      break;
    case WebMouseEvent::Type::kMouseUp:
      type = u"mouseup";
      embedded_object_with_mouse_ = nullptr;
      if (Frame* const frame = document_->GetFrame()) {
        frame->Top().GetFrameWidget().SetMouseCapture(*frame, false);
      }
      break;
  }
  if (element_frame) {
    element.GetDocument().EnsureEventHandler().HandleTargetedMouseEvent(
        element, mouse_event, type, coalesced_events, predicted_events);
  }
  return WebInputEventResult::kHandledSystem;
}

WebInputEventResult EventHandler::HandleTargetedMouseEvent(
    Element& target,
    const WebMouseEvent& mouse_event,
    std::u16string_view type,
    const std::vector<WebMouseEvent>& coalesced_events,
    const std::vector<WebMouseEvent>& predicted_events) {
  mouse_event_manager_->SetClickCount(mouse_event.click_count);
  return pointer_event_manager_->DirectDispatchMousePointerEvent(
      target, mouse_event, type, coalesced_events, predicted_events);
}

WebInputEventResult EventHandler::HandleMouseMoveOrLeaveEvent(
    const WebMouseEvent& mouse_event,
    const std::vector<WebMouseEvent>& coalesced_events,
    const std::vector<WebMouseEvent>& predicted_events) {
  Window* const window = document_->DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame) {
    return WebInputEventResult::kNotHandled;
  }

  mouse_event_manager_->SetLastKnownMousePosition(mouse_event);
  hover_task_ = 0;

  // Mouse states need to be reset when mouse move with no button down.
  // This is for popup/context_menu opened at mouse_down event and
  // mouse_release is not handled in page.
  // crbug.com/527582
  if (mouse_event.button == WebPointerProperties::Button::kNoButton &&
      !mouse_event.IsFake()) {
    mouse_event_manager_->ReleaseMousePress();
    ReleaseMouseCaptureFromLocalRoot();
  }

  HitTestRequest::HitTestRequestType hit_type = HitTestRequest::kMove;
  if (mouse_event_manager_->MousePressed()) {
    hit_type |= HitTestRequest::kActive;
  }

  // We don't want to do a hit-test in MouseLeave scenarios because there
  // might actually be some other frame above this one at the specified
  // coordinate. So we avoid the hit test but still clear the hover/active
  // state.
  MouseEventTarget mouse_event_target = {
      .result = HitTestResult(HitTestRequest(hit_type), HitTestLocation())};
  if (mouse_event.type == WebMouseEvent::Type::kMouseLeave) {
    document_->UpdateHoverActiveState(HitTestRequest(hit_type), nullptr);
  } else {
    mouse_event_target = GetMouseEventTarget(hit_type, mouse_event);
  }
  Element* const target = mouse_event_target.ElementOrNull();
  Frame* const current_subframe = mouse_event_target.subframe;
  const base::WeakPtr<Frame> subframe =
      current_subframe ? current_subframe->GetWeakPtr() : nullptr;

  // We want mouseouts to happen first, from the inside out.  First send a
  // move event to the last subframe so that it will fire mouseouts.
  if (last_mouse_move_event_subframe_ &&
      IsDescendantOf(*last_mouse_move_event_subframe_, *frame) &&
      last_mouse_move_event_subframe_.get() != current_subframe) {
    WebMouseEvent leave = mouse_event;
    leave.type = WebMouseEvent::Type::kMouseLeave;
    if (Document* const last_document =
            event_handling_util::DocumentOf(*last_mouse_move_event_subframe_)) {
      last_document->EnsureEventHandler().HandleMouseMoveOrLeaveEvent(
          leave, /*coalesced_events=*/{}, /*predicted_events=*/{});
    }
  }

  WebInputEventResult event_result = WebInputEventResult::kNotHandled;
  if (current_subframe) {
    // Update over/out state before passing the event to the subframe.
    pointer_event_manager_->SendMouseAndPointerBoundaryEvents(
        EffectiveMouseEventTargetElement(target), mouse_event);

    // Event dispatch in sendMouseAndPointerBoundaryEvents may have caused the
    // subframe of the target node to be detached from its LocalFrameView, in
    // which case the event should not be passed.
    if (Document* const subframe_document =
            subframe ? event_handling_util::DocumentOf(*subframe) : nullptr) {
      // PassMouseMoveEventToSubframe().
      event_result =
          subframe_document->EnsureEventHandler().HandleMouseMoveOrLeaveEvent(
              mouse_event, coalesced_events, predicted_events);
      if (event_result == WebInputEventResult::kNotHandled) {
        event_result = WebInputEventResult::kHandledSystem;
      }
    }
  }

  last_mouse_move_event_subframe_ = subframe;

  if (event_result != WebInputEventResult::kNotHandled) {
    return event_result;
  }
  event_result = pointer_event_manager_->SendMousePointerEvent(
      EffectiveMouseEventTargetElement(target), mouse_event, coalesced_events,
      predicted_events);
  // Since there is no default action for the mousemove event, MouseEventManager
  // handles drag for text selection even when js cancels the mouse move event.
  // https://w3c.github.io/uievents/#event-type-mousemove
  if (event_result == WebInputEventResult::kNotHandled ||
      event_result == WebInputEventResult::kHandledApplication) {
    event_result = mouse_event_manager_->HandleMouseDraggedEvent(
        mouse_event, mouse_event_target.result);
  }
  if (mouse_event.type == WebMouseEvent::Type::kMouseLeave) {
    pointer_event_manager_->RemoveLastMousePosition();
  }
  return event_result;
}

WebInputEventResult EventHandler::HandleMousePressEvent(
    const WebMouseEvent& mouse_event) {
  mouse_event_manager_->HandleMousePressEventUpdateStates(mouse_event);
  Window* const window = document_->DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame) {
    return WebInputEventResult::kNotHandled;
  }
  const base::WeakPtr<Frame> weak_frame = frame->GetWeakPtr();

  MouseEventTarget target =
      GetMouseEventTarget(HitTestRequest::kActive, mouse_event);
  Node* const inner_node = target.result.InnerNode();
  if (!inner_node) {
    mouse_event_manager_->InvalidateClick();
    return WebInputEventResult::kNotHandled;
  }

  mouse_event_manager_->SetMousePressNode(inner_node);
  document_->SetSequentialFocusNavigationStartingPoint(inner_node);

  if (target.subframe) {
    // PassMousePressEventToSubframe().
    const base::WeakPtr<Frame> subframe = target.subframe->GetWeakPtr();
    selection_controller_->PassMousePressEventToSubframe(
        target.result,
        event_handling_util::ConvertFromRootFrame(
            *frame, gfx::ToFlooredPoint(mouse_event.position_in_widget)));
    // The focus that a caret brings here may have taken the frame away.
    Document* const subframe_document =
        subframe ? event_handling_util::DocumentOf(*subframe) : nullptr;
    WebInputEventResult result =
        subframe_document
            ? subframe_document->EnsureEventHandler().HandleMousePressEvent(
                  mouse_event)
            : WebInputEventResult::kNotHandled;
    if (result == WebInputEventResult::kNotHandled) {
      result = WebInputEventResult::kHandledSystem;
    }
    if (mouse_event_manager_->MousePressed()) {
      Element* const subframe_owner = subframe ? subframe->Owner() : nullptr;
      capturing_subframe_element_ =
          subframe_owner ? subframe_owner : target.result.InnerElement();
    }

    mouse_event_manager_->InvalidateClick();
    return result;
  }

  frame->NotifyUserActivation();

  mouse_event_manager_->SetMouseDown(target.ElementOrNull(),
                                     mouse_event.click_count);

  WebInputEventResult event_result =
      pointer_event_manager_->SendMousePointerEvent(
          EffectiveMouseEventTargetElement(target.ElementOrNull()), mouse_event,
          /*coalesced_events=*/{}, /*predicted_events=*/{});

  // The selection's state is initialized after dispatching mousedown
  // event in order not to keep the selection by DOM APIs because we can't
  // give the user the chance to handle the selection by user action like
  // dragging if we keep the selection in case of mousedown. FireFox also has
  // the same behavior and it's more compatible with other browsers.
  selection_controller_->InitializeSelectionState();

  if (event_result == WebInputEventResult::kNotHandled) {
    event_result = mouse_event_manager_->HandleMouseFocus(
        window->GetInputDeviceCapabilities()->FiresTouchEvents(
            /*fires_touch=*/false));
  }

  if (event_result == WebInputEventResult::kNotHandled) {
    // Outermost main frames don't implicitly capture mouse input on MouseDown,
    // all subframes do (regardless of whether local or remote or fenced).
    if (weak_frame && weak_frame->Parent()) {
      CaptureMouseEventsToWidget(true);
    }

    // ShouldRefetchEventTarget().
    if (!inner_node->ParentNode()) {
      target = HitTestForMouseEvent(
          HitTestRequest::kReadOnly | HitTestRequest::kActive, mouse_event);
    }
    event_result =
        mouse_event_manager_->HandleMousePressEvent(mouse_event, target.result);
  }
  return event_result;
}

WebInputEventResult EventHandler::HandleMouseReleaseEvent(
    const WebMouseEvent& mouse_event) {
  mouse_event_manager_->ReleaseMousePress();
  mouse_event_manager_->SetLastKnownMousePosition(mouse_event);

  const MouseEventTarget target =
      GetMouseEventTarget(HitTestRequest::kRelease, mouse_event);
  if (target.subframe) {
    return event_handling_util::DocumentOf(*target.subframe)
        ->EnsureEventHandler()
        .HandleMouseReleaseEvent(mouse_event);
  }

  // A drag with Alt over a link has selected its text, which does not follow
  // it.
  const bool skip_click_dispatch =
      selection_controller_->HasExtendedSelection() &&
      IsSelectionOverLink(mouse_event, target.result);
  WebInputEventResult event_result =
      pointer_event_manager_->SendMousePointerEvent(
          EffectiveMouseEventTargetElement(target.ElementOrNull()), mouse_event,
          /*coalesced_events=*/{}, /*predicted_events=*/{},
          skip_click_dispatch);

  if (event_result == WebInputEventResult::kNotHandled) {
    event_result = mouse_event_manager_->HandleMouseReleaseEvent(mouse_event,
                                                                 target.result);
  }

  mouse_event_manager_->HandleMouseReleaseEventUpdateStates();

  // crbug.com/1053385 release mouse capture only if there are no more mouse
  // buttons depressed
  if (!mouse_event.HasButtonDown()) {
    ReleaseMouseCaptureFromLocalRoot();
  }
  return event_result;
}

WebInputEventResult EventHandler::HandleWheelEvent(
    const WebMouseWheelEvent& event) {
  return mouse_wheel_event_manager_->HandleWheelEvent(event);
}

WebInputEventResult EventHandler::SendContextMenuEvent(
    const WebMouseEvent& mouse_event,
    Element* override_target_element) {
  // Clear mouse press state to avoid initiating a drag while context menu is
  // up.
  mouse_event_manager_->ReleaseMousePress();

  // This hit test must not modify the hover/active state. The input event
  // handler calling into this method should have done it by now
  // (https://crbug.com/358393574).
  Element* const target_element =
      override_target_element
          ? override_target_element
          : HitTestForMouseEvent(
                HitTestRequest::kActive | HitTestRequest::kReadOnly,
                mouse_event)
                .ElementOrNull();
  document_->UpdateStyleAndLayout();
  return mouse_event_manager_
      ->DispatchMouseEvent(EffectiveMouseEventTargetElement(target_element),
                           u"contextmenu", mouse_event,
                           /*last_position=*/nullptr,
                           /*related_target=*/nullptr)
      .result;
}

WebInputEventResult EventHandler::ShowNonLocatedContextMenu() {
  constexpr float kContextMenuMargin = 1;

  Window* const window = document_->DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame) {
    return WebInputEventResult::kNotHandled;
  }

  Element* focused_element = document_->FocusedElement();
  gfx::PointF location_in_root_frame;
  const FrameSelection* const selection = document_->ExistingFrameSelection();
  if (ShouldShowContextMenuAtSelection(selection)) {
    // If selection is a caret and is inside an anchor element, then set that
    // as the "focused" element so we can show "open link" option in context
    // menu.
    const SelectionInDomTree visible_selection =
        selection->ComputeVisibleSelectionInDomTree().AsSelection();
    if (visible_selection.IsCaret()) {
      if (Element* const anchor_element = EnclosingAnchorElement(
              visible_selection.ComputeStartPosition())) {
        focused_element = anchor_element;
      }
    }
    location_in_root_frame = event_handling_util::ConvertToRootFrame(
        *frame,
        gfx::PointF(ContextMenuPointAtSelection(*selection, focused_element)));
  } else if (focused_element) {
    document_->UpdateStyleAndLayout();
    location_in_root_frame = event_handling_util::ConvertToRootFrame(
        *frame,
        gfx::PointF(FocusedElementRectForNonLocatedContextMenu(*focused_element)
                        .CenterPoint()));
  } else {
    location_in_root_frame =
        gfx::PointF(kContextMenuMargin, kContextMenuMargin);
  }

  // Use the focused node as the target for hover and active.
  document_->UpdateHoverActiveState(HitTestRequest(HitTestRequest::kActive),
                                    focused_element);

  // The contextmenu event is a mouse event even when invoked using the
  // keyboard.  This is required for web compatibility.
  const MachineMouse::Display display =
      MachineMouse::Display::Of(window->Start());
  WebMouseEvent mouse_event;
  mouse_event.type = WebMouseEvent::Type::kMouseUp;
  mouse_event.time_stamp = base::TimeTicks::Now();
  mouse_event.position_in_widget =
      gfx::PointF(gfx::ToFlooredPoint(location_in_root_frame));
  // LocalRootToScreenDIPs().
  mouse_event.position_in_screen =
      gfx::PointF(gfx::ToCeiledPoint(
          gfx::ScalePoint(event_handling_util::ConvertToWindow(
                              event_handling_util::LocalRootOf(*frame),
                              mouse_event.position_in_widget),
                          static_cast<float>(1 / display.scale)))) +
      display.origin.OffsetFromOrigin();
  return SendContextMenuEvent(mouse_event, focused_element);
}

EventHandler::MouseEventTarget EventHandler::GetMouseEventTarget(
    HitTestRequest::HitTestRequestType request_type,
    const WebMouseEvent& mouse_event) {
  if (mouse_event.type == WebMouseEvent::Type::kMouseDown) {
    return HitTestForMouseEvent(request_type, mouse_event);
  }
  Frame* const subframe =
      LocalSubframeOf(event_handling_util::SubframeForTargetNode(
          capturing_subframe_element_.Get()));
  Element* const capture_target =
      subframe ? capturing_subframe_element_.Get()
               : pointer_event_manager_->GetMouseCaptureTarget();
  const Frame* const frame = document_->GetFrame();
  if (!capture_target || !frame) {
    return HitTestForMouseEvent(request_type, mouse_event);
  }
  const HitTestRequest request(request_type);
  PhysicalOffset point =
      PhysicalOffset::FromPointFRound(event_handling_util::ConvertFromRootFrame(
          *frame, mouse_event.position_in_widget));
  HitTestResult result(request, HitTestLocation(point));
  if (const LayoutObject* const layout_object =
          capture_target->GetLayoutObject()) {
    point = AbsoluteToLocalPoint(*layout_object, point);
  }
  result.SetNodeAndPosition(capture_target, point);
  document_->UpdateHoverActiveState(request, capture_target);
  return {.result = result, .subframe = subframe};
}

EventHandler* EventHandler::SubframeHandlerOf(Element* target) const {
  Frame* const frame =
      target
          ? LocalSubframeOf(event_handling_util::SubframeForTargetNode(target))
          : nullptr;
  Document* const document =
      frame ? event_handling_util::DocumentOf(*frame) : nullptr;
  return document ? &document->EnsureEventHandler() : nullptr;
}

WebInputEventResult EventHandler::UpdateDragAndDrop(
    const WebMouseEvent& event,
    DataTransfer& data_transfer) {
  WebInputEventResult event_result = WebInputEventResult::kNotHandled;
  if (!document_->GetLayoutView()) {
    return event_result;
  }

  const HitTestResult result = event_handling_util::PerformMouseEventHitTest(
      *document_, event.position_in_widget, HitTestRequest::kReadOnly);
  // Drag events should never go to text nodes (following IE, and proper
  // mouseover/out dispatch), nor to a pseudo-element.
  Element* new_target = result.InnerElement();

  // The drag target could be something inside a UA shadow root, in which case
  // it should be retargeted to the shadow host.
  const ShadowRoot* containing_root =
      new_target ? new_target->ContainingShadowRoot() : nullptr;
  while (containing_root && containing_root->IsUserAgent()) {
    new_target = containing_root->Host();
    containing_root = new_target->ContainingShadowRoot();
  }

  // Blink scrolls a box here whose edge the mouse rests at.

  if (drag_target_.Get() != new_target) {
    // FIXME: this ordering was explicitly chosen to match WinIE. However,
    // it is sometimes incorrect when dragging within subframes, as seen with
    // web_tests/fast/events/drag-in-frames.html.
    //
    // Moreover, this ordering conforms to section 7.9.4 of the HTML 5 spec.
    // <http://dev.w3.org/html5/spec/Overview.html#drag-and-drop-processing-model>.
    if (EventHandler* const handler = SubframeHandlerOf(new_target)) {
      event_result = handler->UpdateDragAndDrop(event, data_transfer);
    } else if (new_target) {
      // As per section 7.9.4 of the HTML 5 spec., we must always fire a drag
      // event before firing a dragenter, dragleave, or dragover event.
      if (mouse_event_manager_->HasDragSource()) {
        // For now we don't care if event handler cancels default behavior,
        // since there is none.
        mouse_event_manager_->DispatchDragSrcEvent(u"drag", event);
      }
      event_result = mouse_event_manager_->DispatchDragEvent(
          u"dragenter", *new_target, drag_target_, event, data_transfer);
    }

    if (EventHandler* const handler = SubframeHandlerOf(drag_target_)) {
      event_result = handler->UpdateDragAndDrop(event, data_transfer);
    } else if (drag_target_) {
      mouse_event_manager_->DispatchDragEvent(u"dragleave", *drag_target_,
                                              new_target, event, data_transfer);
    }

    if (new_target) {
      // We do not explicitly call m_mouseEventManager->dispatchDragEvent here
      // because it could ultimately result in the appearance that two dragover
      // events fired. So, we mark that we should only fire a dragover event on
      // the next call to this function.
      should_only_fire_drag_over_event_ = true;
    }
  } else {
    if (EventHandler* const handler = SubframeHandlerOf(new_target)) {
      event_result = handler->UpdateDragAndDrop(event, data_transfer);
    } else if (new_target) {
      // Note, when dealing with sub-frames, we may need to fire only a dragover
      // event as a drag event may have been fired earlier.
      if (!should_only_fire_drag_over_event_ &&
          mouse_event_manager_->HasDragSource()) {
        // For now we don't care if event handler cancels default behavior,
        // since there is none.
        mouse_event_manager_->DispatchDragSrcEvent(u"drag", event);
      }
      event_result = mouse_event_manager_->DispatchDragEvent(
          u"dragover", *new_target, /*related_target=*/nullptr, event,
          data_transfer);
      should_only_fire_drag_over_event_ = false;
    }
  }
  drag_target_ = new_target;

  return event_result;
}

void EventHandler::CancelDragAndDrop(const WebMouseEvent& event,
                                     DataTransfer& data_transfer) {
  if (EventHandler* const handler = SubframeHandlerOf(drag_target_)) {
    handler->CancelDragAndDrop(event, data_transfer);
  } else if (drag_target_) {
    if (mouse_event_manager_->HasDragSource()) {
      mouse_event_manager_->DispatchDragSrcEvent(u"drag", event);
    }
    mouse_event_manager_->DispatchDragEvent(u"dragleave", *drag_target_,
                                            /*related_target=*/nullptr, event,
                                            data_transfer);
  }
  ClearDragState();
}

WebInputEventResult EventHandler::PerformDragAndDrop(
    const WebMouseEvent& event,
    DataTransfer& data_transfer) {
  WebInputEventResult result = WebInputEventResult::kNotHandled;
  if (EventHandler* const handler = SubframeHandlerOf(drag_target_)) {
    result = handler->PerformDragAndDrop(event, data_transfer);
  } else if (drag_target_) {
    result = mouse_event_manager_->DispatchDragEvent(u"drop", *drag_target_,
                                                     /*related_target=*/nullptr,
                                                     event, data_transfer);
  }
  ClearDragState();
  return result;
}

void EventHandler::ClearDragState() {
  drag_target_ = nullptr;
  capturing_subframe_element_ = nullptr;
  ReleaseMouseCaptureFromLocalRoot();
  should_only_fire_drag_over_event_ = false;
}

void EventHandler::DragSourceEndedAt(const WebMouseEvent& event,
                                     DragOperation operation) {
  // Asides from routing the event to the correct frame, the hit test is also an
  // opportunity for Layer to update the :hover and :active pseudoclasses.
  const MouseEventTarget target =
      HitTestForMouseEvent(HitTestRequest::kRelease, event);
  Document* const document =
      target.subframe ? event_handling_util::DocumentOf(*target.subframe)
                      : nullptr;
  if (document) {
    document->EnsureEventHandler().DragSourceEndedAt(event, operation);
    return;
  }
  mouse_event_manager_->DragSourceEndedAt(event, operation);
}

void EventHandler::HandlePointerInterruption(base::TimeTicks time_stamp) {
  pointer_event_manager_->HandlePointerInterruption(time_stamp);
}

EventHandler::MouseEventTarget EventHandler::HitTestForMouseEvent(
    HitTestRequest::HitTestRequestType request_type,
    const WebMouseEvent& mouse_event) {
  const HitTestResult result = event_handling_util::PerformMouseEventHitTest(
      *document_, mouse_event.position_in_widget, request_type);
  if (!result.GetHitTestRequest().ReadOnly()) {
    document_->UpdateHoverActiveState(result.GetHitTestRequest(),
                                      result.InnerPossiblyPseudoElement());
  }
  return {.result = result,
          .subframe =
              LocalSubframeOf(event_handling_util::GetTargetSubframe(result))};
}

Element* EventHandler::EffectiveMouseEventTargetElement(
    Element* target_element) const {
  Element* const capture_target =
      pointer_event_manager_->GetMouseCaptureTarget();
  return capture_target ? capture_target : target_element;
}

Frame* EventHandler::LocalSubframeOf(Frame* frame) const {
  const Window* const window = document_->DefaultView();
  // A frame of another process gets the mouse from the browser process.
  return frame && window &&
                 IsInSameProcess(window->Process(),
                                 frame->DomWindow()->Process())
             ? frame
             : nullptr;
}

bool EventHandler::IsPointerEventActive(int32_t pointer_id) const {
  return pointer_event_manager_->IsActive(pointer_id);
}

void EventHandler::SetPointerCapture(int32_t pointer_id, Element& target) {
  if (pointer_event_manager_->SetPointerCapture(pointer_id, target)) {
    CaptureMouseEventsToWidget(true);
  }
}

void EventHandler::ReleasePointerCapture(int32_t pointer_id,
                                         const Element& target) {
  if (pointer_event_manager_->ReleasePointerCapture(pointer_id, target)) {
    CaptureMouseEventsToWidget(false);
  }
}

bool EventHandler::HasPointerCapture(int32_t pointer_id,
                                     const Element& target) const {
  return pointer_event_manager_->HasPointerCapture(pointer_id, target);
}

void EventHandler::CaptureMouseEventsToWidget(bool capture) {
  Frame* const frame = document_->GetFrame();
  if (!frame) {
    return;
  }
  Frame& local_root = event_handling_util::LocalRootOf(*frame);
  Document* const document = event_handling_util::DocumentOf(local_root);
  if (!document) {
    return;
  }
  EventHandler& event_handler = document->EnsureEventHandler();
  if (capture == event_handler.is_widget_capturing_mouse_events_) {
    return;
  }
  local_root.Top().GetFrameWidget().SetMouseCapture(local_root, capture);
  event_handler.is_widget_capturing_mouse_events_ = capture;
}

void EventHandler::ReleaseMouseCaptureFromLocalRoot() {
  CaptureMouseEventsToWidget(false);

  Frame* const frame = document_->GetFrame();
  Document* const document = frame
                                 ? event_handling_util::DocumentOf(
                                       event_handling_util::LocalRootOf(*frame))
                                 : nullptr;
  if (document) {
    document->EnsureEventHandler().ReleaseMouseCaptureFromCurrentFrame();
  }
}

void EventHandler::ReleaseMouseCaptureFromCurrentFrame() {
  if (Frame* const subframe =
          LocalSubframeOf(event_handling_util::SubframeForTargetNode(
              capturing_subframe_element_.Get()))) {
    event_handling_util::DocumentOf(*subframe)
        ->EnsureEventHandler()
        .ReleaseMouseCaptureFromCurrentFrame();
  }
  pointer_event_manager_->ReleaseMousePointerCapture();
  capturing_subframe_element_ = nullptr;
}

void EventHandler::ScheduleHoverStateUpdate() {
  Window* const window = document_->DefaultView();
  WindowTasks* const tasks = window ? window->GetTasks() : nullptr;
  if (hover_task_ || !tasks || mouse_event_manager_->IsMousePositionUnknown()) {
    return;
  }
  hover_task_ = ++last_hover_task_;
  tasks->PostTask(TaskType::kUserInteraction,
                  base::BindOnce(
                      [](const cppgc::WeakPersistent<EventHandler>& handler,
                         uint64_t task) {
                        if (handler && handler->hover_task_ == task) {
                          handler->hover_task_ = 0;
                          handler->HoverTimerFired();
                        }
                      },
                      cppgc::WeakPersistent<EventHandler>(this), hover_task_));
}

void EventHandler::HoverTimerFired() {
  const HitTestResult result = event_handling_util::PerformMouseEventHitTest(
      *document_, mouse_event_manager_->LastKnownMousePosition(),
      HitTestRequest::kMove);
  document_->UpdateHoverActiveState(result.GetHitTestRequest(),
                                    result.InnerPossiblyPseudoElement());
}

Node* EventHandler::MousePressNode() const {
  return mouse_event_manager_->MousePressNode();
}

void EventHandler::MarkHoverStateDirty() {
  mouse_event_manager_->MarkHoverStateDirty();
}

void EventHandler::RecomputeMouseHoverStateIfNeeded() {
  mouse_event_manager_->RecomputeMouseHoverStateIfNeeded();
}

void EventHandler::NodeWillBeRemoved(Node& node) {
  mouse_event_manager_->NodeWillBeRemoved(node);
  pointer_event_manager_->NodeWillBeRemoved(node);
  mouse_wheel_event_manager_->NodeWillBeRemoved(node);
}

void EventHandler::HandlePseudoElementRemoval(PseudoElement& pseudo_element,
                                              Element& parent) {
  mouse_event_manager_->PseudoElementWillBeRemoved(pseudo_element, parent);
  pointer_event_manager_->PseudoElementWillBeRemoved(pseudo_element, parent);
}

}  // namespace mitto
