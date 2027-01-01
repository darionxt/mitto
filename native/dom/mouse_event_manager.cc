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

#include "mitto/dom/mouse_event_manager.h"

#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/boundary_event_dispatcher.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/data_object.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/document.h"
#include "mitto/dom/drag_controller.h"
#include "mitto/dom/drag_event.h"
#include "mitto/dom/drag_operation.h"
#include "mitto/dom/editing_forward.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/input_device_capabilities.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/machine_cursor.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/mouse_event_geometry.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/page_animator.h"
#include "mitto/dom/pointer_event.h"
#include "mitto/dom/pointer_event_factory.h"
#include "mitto/dom/position.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/selection_controller.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/ui_event_with_key_state.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/vector2d.h"

namespace mitto {
namespace {

using AccessPolicy = DataTransfer::DataTransferAccessPolicy;

// How far the mouse goes before a drag begins, in the pixels of layout.
constexpr int kDragThreshold = 4;

// MouseEventBoundaryEventDispatcher.
class MouseBoundaryDispatcher final : public BoundaryEventDispatcher {
 public:
  MouseBoundaryDispatcher(MouseEventManager& manager,
                          const WebMouseEvent& mouse_event)
      : BoundaryEventDispatcher(u"mouseover",
                                u"mouseout",
                                u"mouseenter",
                                u"mouseleave"),
        manager_(manager),
        mouse_event_(mouse_event) {}

 protected:
  void Dispatch(Node& target,
                Node* related_target,
                std::u16string_view type,
                bool check_for_listener) override {
    manager_.DispatchMouseEvent(&target, type, mouse_event_,
                                /*last_position=*/nullptr, related_target,
                                check_for_listener);
  }

 private:
  MouseEventManager& manager_;
  const WebMouseEvent& mouse_event_;
};

SelectionController& GetSelectionController(Document& document) {
  return document.EnsureEventHandler().GetSelectionController();
}

// IsInPasswordField() of where the selection of the document starts.
bool SelectionIsInPasswordField(Document& document) {
  document.UpdateStyleAndLayout();
  const TextControlElement* const text_control =
      EnclosingTextControl(document.EnsureFrameSelection()
                               .ComputeVisibleSelectionInDomTree()
                               .Start());
  return text_control && IsHTMLElementNamed(*text_control, u"input") &&
         static_cast<const HTMLInputElement*>(text_control)
             ->GetInputType()
             .IsPasswordInputType();
}

// Whether the selection of the document holds all of `element`, which is in the
// element that has the focus.
bool IsSelectedInsideFocusedElement(Element& element) {
  const Document& document = element.GetDocument();
  const Element* const focused_element = document.FocusedElement();
  const FrameSelection* const frame_selection =
      document.ExistingFrameSelection();
  if (!focused_element || focused_element == &element || !frame_selection ||
      !focused_element->Contains(&element)) {
    return false;
  }
  const VisibleSelection selection =
      frame_selection->ComputeVisibleSelectionInDomTree();
  if (!selection.IsRange()) {
    return false;
  }
  // IsNodeFullyContained().
  const EphemeralRange range = selection.ToNormalizedEphemeralRange();
  return !range.IsNull() &&
         NodeTraversal::CommonAncestor(*range.StartPosition().AnchorNode(),
                                       element) &&
         ComparePositions(range.StartPosition(),
                          Position::BeforeNode(element)) <= 0 &&
         ComparePositions(Position::AfterNode(element), range.EndPosition()) <=
             0;
}

}  // namespace

ElementUnderPointer::ElementUnderPointer() = default;
ElementUnderPointer::~ElementUnderPointer() = default;

void ElementUnderPointer::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
}

void ElementUnderPointer::Set(Element* element) {
  element_ = element;
  is_original_removed_ = false;
}

void ElementUnderPointer::NodeWillBeRemoved(Node& node) {
  if (!element_ || !node.IsShadowIncludingInclusiveAncestorOf(
                       event_handling_util::OriginatingNodeOf(*element_))) {
    return;
  }
  Node* remaining_node = node.ParentNode();
  CHECK(remaining_node);
  if (remaining_node->IsShadowRoot()) {
    remaining_node = remaining_node->ParentOrShadowHostNode();
  }
  element_ = remaining_node->IsElementNode()
                 ? static_cast<Element*>(remaining_node)
                 : nullptr;
  is_original_removed_ = true;
}

void ElementUnderPointer::PseudoElementWillBeRemoved(
    PseudoElement& pseudo_element,
    Element& parent) {
  if (element_.Get() != &pseudo_element) {
    return;
  }
  element_ = &parent;
  is_original_removed_ = true;
}

MouseEventManager::MouseEventManager(Document& document)
    : document_(&document) {}

MouseEventManager::~MouseEventManager() = default;

void MouseEventManager::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(element_under_mouse_);
  visitor->Trace(mousedown_element_);
  visitor->Trace(mouse_press_node_);
}

// static
void MouseEventManager::SetCoordinates(const WebMouseEvent& mouse_event,
                                       const Window* window,
                                       bindings::MouseEventInit& init) {
  if (window && window->GetFrame()) {
    gfx::PointF client_point = event_handling_util::ConvertFromRootFrame(
        *window->GetFrame(), mouse_event.position_in_widget);
    client_point.Scale(1.0f / LayoutZoomFactor(window));
    init.client_x = client_point.x();
    init.client_y = client_point.y();
  }
  init.screen_x = mouse_event.position_in_screen.x();
  init.screen_y = mouse_event.position_in_screen.y();
}

MouseEventManager::Dispatched MouseEventManager::DispatchMouseEvent(
    Node* target,
    std::u16string_view type,
    const WebMouseEvent& mouse_event,
    const gfx::PointF* last_position,
    Node* related_target,
    bool check_for_listener) {
  if (!target || (check_for_listener && !target->HasEventListeners(type))) {
    return {};
  }

  // SetMouseEventAttributes().
  Window* const window = target->GetDocument().DefaultView();
  const bool is_enter_or_leave = type == u"mouseenter" || type == u"mouseleave";
  const bool is_click = type == u"click" || type == u"auxclick";
  bindings::PointerEventInit init;
  init.bubbles = !is_enter_or_leave;
  init.cancelable = !is_enter_or_leave;
  init.composed = !is_enter_or_leave;
  init.view = window;
  init.detail =
      is_click || type == u"mousedown" || type == u"mouseup" ? click_count_ : 0;
  init.related_target = related_target;
  SetCoordinates(mouse_event, window, init);
  if (last_position && mouse_event.type == WebMouseEvent::Type::kMouseMove) {
    // movementX/Y is type int for now, so we need to truncated the coordinates
    // before calculate movement.
    init.movement_x =
        base::saturated_cast<int>(mouse_event.position_in_screen.x()) -
        base::saturated_cast<int>(last_position->x());
    init.movement_y =
        base::saturated_cast<int>(mouse_event.position_in_screen.y()) -
        base::saturated_cast<int>(last_position->y());
  }
  init.button = static_cast<int16_t>(mouse_event.button);
  init.buttons =
      MouseEvent::WebInputEventModifiersToButtons(mouse_event.modifiers);
  UIEventWithKeyState::SetFromWebInputEventModifiers(init,
                                                     mouse_event.modifiers);
  init.source_capabilities =
      window ? window->GetInputDeviceCapabilities()->FiresTouchEvents(false)
             : nullptr;

  MouseEvent* event = nullptr;
  if (is_click || type == u"contextmenu") {
    init.pointer_id = PointerEventFactory::kMouseId;
    init.pointer_type = u"mouse";
    event = bindings::MakeGarbageCollected<PointerEvent>(
        std::u16string(type), init, MouseEvent::kRealOrIndistinguishable);
  } else {
    event =
        bindings::MakeGarbageCollected<MouseEvent>(std::u16string(type), init);
  }
  event->SetPlatformTimeStamp(mouse_event.time_stamp);
  event->SetTrusted(true);
  return {.event = event,
          .result = event_handling_util::ToWebInputEventResult(
              target->DispatchEventWithResult(event))};
}

WebInputEventResult MouseEventManager::DispatchMouseClickIfNeeded(
    Element* mouse_release_target,
    Element* captured_click_target,
    const WebMouseEvent& mouse_event,
    const PointerEventFactory::PointerTarget& pointer_down_target,
    const PointerEventFactory::PointerTarget& pointer_up_target) {
  const bool should_dispatch_click_event =
      click_count_ > 0 && mousedown_element_ && mouse_release_target &&
      event_handling_util::IsInDocument(mousedown_element_.Get());
  if (!should_dispatch_click_event) {
    return WebInputEventResult::kNotHandled;
  }

  Node* click_target_node = nullptr;
  if (captured_click_target) {
    click_target_node = captured_click_target;
  } else if (mousedown_element_.Get() == mouse_release_target) {
    click_target_node = mouse_release_target;
  } else if (&mousedown_element_->GetDocument() ==
             &mouse_release_target->GetDocument()) {
    click_target_node = FlatTreeTraversal::CommonAncestor(
        event_handling_util::OriginatingNodeOf(*mouse_release_target),
        event_handling_util::OriginatingNodeOf(*mousedown_element_));
  }

  if (!click_target_node) {
    return WebInputEventResult::kNotHandled;
  }

  const bool is_click =
      mouse_event.button == WebPointerProperties::Button::kLeft;
  // In order to match the logic in NodeWillBeRemoved(), don't do anything if
  // the clicked node was removed.
  if (is_click && pointer_down_target.node &&
      pointer_down_target.node->IsConnected() && pointer_up_target.node &&
      pointer_up_target.node->IsConnected()) {
    HTMLElement::HandlePopoverLightDismissForClick(*pointer_down_target.node,
                                                   *pointer_up_target.node);
    HTMLDialogElement::HandleLightDismissForClick(pointer_down_target,
                                                  pointer_up_target);
  }
  return DispatchMouseEvent(click_target_node,
                            is_click ? u"click" : u"auxclick", mouse_event,
                            /*last_position=*/nullptr,
                            /*related_target=*/nullptr)
      .result;
}

WebInputEventResult MouseEventManager::HandleMouseFocus(
    InputDeviceCapabilities* source_capabilities) {
  // The layout needs to be up to date to determine if an element is focusable.
  document_->UpdateStyleAndLayout();

  Element* element =
      element_under_mouse_.Get()
          ? static_cast<Element*>(&event_handling_util::OriginatingNodeOf(
                *element_under_mouse_.Get()))
          : nullptr;
  while (element) {
    const bool is_mouse_focusable = element->IsMouseFocusable();
    if (is_mouse_focusable &&
        element->GetDocument().FocusedElement() == element) {
      return WebInputEventResult::kNotHandled;
    }
    if (is_mouse_focusable || element->IsShadowHostWithDelegatesFocus()) {
      break;
    }
    element = element->FlatTreeParentElement();
  }

  // To fix <rdar://problem/4895428> Can't drag selected ToDo, we don't focus
  // a node on mouse down if it's selected and inside a focused node. It will
  // be focused if the user does a mouseup over it, however, because the
  // mouseup will set a selection inside it, which will call
  // FrameSelection::setFocusedNodeIfNeeded.
  if (element && IsSelectedInsideFocusedElement(*element)) {
    return WebInputEventResult::kNotHandled;
  }

  Frame* const frame = document_->GetFrame();
  if (!frame) {
    return WebInputEventResult::kNotHandled;
  }

  // If focus shift is blocked, we eat the event. Note we should never
  // clear swallowEvent if the page already set it (e.g., by canceling
  // default behavior).
  if (element && !element->IsMouseFocusable()) {
    if (Element* const delegated_target = element->GetFocusableArea()) {
      // If element has a shadow host with a delegated target, we should slide
      // focus on this target only if it is not already focused.
      if (delegated_target->GetDocument().FocusedElement() ==
          delegated_target) {
        return WebInputEventResult::kNotHandled;
      }
      // Use FocusType::kMouse instead of FocusType::kForward
      // in order to prevent :focus-visible from being set
      delegated_target->Focus(FocusParams(SelectionBehaviorOnFocus::kReset,
                                          FocusType::kMouse, {},
                                          FocusTrigger::kUserGesture));
      // If the delegated target is a text control element such as input text,
      // the event is handled.
      if (IsTextControl(*delegated_target)) {
        return WebInputEventResult::kHandledSystem;
      }
      // Else, we should mark it not handled so its selection can be set.
      return WebInputEventResult::kNotHandled;
    }
  }

  // We call setFocusedElement even with !element in order to blur
  // current focus element when a link is clicked; this is expected by
  // some sites that rely on onChange handlers running from form
  // fields before the button click is processed.
  if (!frame->GetFocusController().SetFocusedElement(
          element, frame,
          FocusParams(SelectionBehaviorOnFocus::kNone, FocusType::kMouse, {},
                      FocusTrigger::kScript, /*initiator_frame=*/nullptr,
                      source_capabilities))) {
    return WebInputEventResult::kHandledSystem;
  }
  return WebInputEventResult::kNotHandled;
}

WebInputEventResult MouseEventManager::HandleMousePressEvent(
    const WebMouseEvent& mouse_event,
    const HitTestResult& result) {
  ResetDragSource();

  document_->UpdateStyleAndLayout();

  const bool single_click = mouse_event.click_count <= 1;
  mouse_down_may_start_drag_ = single_click &&
                               !IsSelectionOverLink(mouse_event, result) &&
                               !IsExtendingSelection(mouse_event, result);
  mouse_down_ = mouse_event;

  // We don't do this at the start of mouse down handling,
  // because we don't want to do it until we know we didn't hit a widget.
  if (single_click) {
    if (Frame* const frame = document_->GetFrame()) {
      frame->GetFocusController().FocusDocumentView(frame);
    }
  }

  // A listener of the focus may have changed the document.
  document_->UpdateStyleAndLayout();

  mouse_press_node_ = result.InnerNode();
  document_->SetSequentialFocusNavigationStartingPoint(result.InnerNode());
  drag_start_pos_in_root_frame_ =
      gfx::ToFlooredPoint(mouse_event.position_in_widget);
  mouse_pressed_ = true;

  return GetSelectionController(*document_)
                 .HandleMousePressEvent(mouse_event, result, mouse_down_pos_)
             ? WebInputEventResult::kHandledSystem
             : WebInputEventResult::kNotHandled;
}

WebInputEventResult MouseEventManager::HandleMouseDraggedEvent(
    const WebMouseEvent& mouse_event,
    const HitTestResult& result) {
  // Only handles dragging for mouse left button drag.
  if (mouse_event.button != WebPointerProperties::Button::kLeft) {
    mouse_down_may_start_drag_ = false;
    return WebInputEventResult::kNotHandled;
  }

  // The mouse leaves the document here when a drag is over.
  if (!mouse_pressed_ || mouse_event.type == WebMouseEvent::Type::kMouseLeave) {
    return WebInputEventResult::kNotHandled;
  }

  // The listeners of the move may have changed the document, or taken it away.
  document_->UpdateStyleAndLayout();
  if (!document_->GetLayoutView()) {
    return WebInputEventResult::kNotHandled;
  }

  if (HandleDrag(mouse_event)) {
    return WebInputEventResult::kHandledApplication;
  }

  const Node* const target_node = result.InnerNode();
  if (!target_node) {
    return WebInputEventResult::kNotHandled;
  }
  if (!target_node->GetLayoutObject()) {
    const Node* const parent = FlatTreeTraversal::Parent(*target_node);
    if (!parent || !parent->GetLayoutObject() ||
        (IsHTMLElementNamed(*parent, u"select") &&
         static_cast<const HTMLSelectElement*>(parent)->UsesMenuList())) {
      return WebInputEventResult::kNotHandled;
    }
  }

  mouse_down_may_start_drag_ = false;
  return GetSelectionController(*document_)
      .HandleMouseDraggedEvent(result, mouse_down_pos_);
}

bool MouseEventManager::HandleDrag(const WebMouseEvent& mouse_event) {
  DragController* const drag_controller = GetDragController();
  if (!drag_controller) {
    return false;
  }

  if (mouse_down_may_start_drag_) {
    const HitTestLocation location{PhysicalOffset(mouse_down_pos_)};
    HitTestResult result(HitTestRequest(HitTestRequest::kReadOnly), location);
    HitTestView(*document_->GetLayoutView(), location, result);
    DragState& state = drag_controller->GetDragState();
    if (Node* const node = result.InnerNode()) {
      state.drag_src = DragController::DraggableNode(*node, mouse_down_pos_,
                                                     state.drag_type);
    } else {
      ResetDragSource();
    }

    if (!state.drag_src) {
      mouse_down_may_start_drag_ = false;  // no element is draggable
    }
  }

  if (!mouse_down_may_start_drag_) {
    // A press on what can't be selected does not select from there. Blink takes
    // such a move for a scroll of the box there if that scrolls.
    return !GetSelectionController(*document_).MouseDownMayStartSelect();
  }

  if (!DragThresholdExceeded(
          gfx::ToFlooredPoint(mouse_event.position_in_widget))) {
    ResetDragSource();
    return true;
  }

  if (!TryStartDrag(mouse_event)) {
    // Something failed to start the drag, clean up.
    ClearDragDataTransfer();
    ResetDragSource();
  } else {
    // Once we're past the drag threshold, we don't want to treat this gesture
    // as a click.
    InvalidateClick();

    // When a drag starts we need to suppress the pointer event stream for the
    // corresponding pointer.
    document_->EnsureEventHandler().HandlePointerInterruption(
        mouse_event.time_stamp);
  }

  mouse_down_may_start_drag_ = false;
  return true;
}

bool MouseEventManager::TryStartDrag(const WebMouseEvent& mouse_event) {
  // The DataTransfer would only be non-empty if we missed a dragEnd.
  // Clear it anyway, just to make sure it gets numbified.
  ClearDragDataTransfer();

  DragController& drag_controller = *GetDragController();
  DataTransfer* const data_transfer =
      DataTransfer::Create(DataTransfer::kDragAndDrop, AccessPolicy::kWritable,
                           DataObject::Create());
  drag_controller.GetDragState().drag_data_transfer = data_transfer;
  if (!drag_controller.PopulateDragDataTransfer(*document_, mouse_down_pos_)) {
    return false;
  }

  if (DispatchDragSrcEvent(u"dragstart", mouse_down_) !=
      WebInputEventResult::kNotHandled) {
    return false;
  }

  // Dispatching the event could cause the frame to be detached, or show another
  // document there, or take what is dragged away.
  if (!GetDragController() || !HasDragSource()) {
    return false;
  }

  // Do not start dragging in password field.
  if (drag_controller.GetDragState().drag_type ==
          DragSourceAction::kSelection &&
      SelectionIsInPasswordField(*document_)) {
    return false;
  }

  // Set the clipboard access policy to protected
  // (https://html.spec.whatwg.org/multipage/dnd.html#concept-dnd-p) to
  // prevent changes in the clipboard after dragstart event has been fired:
  // https://html.spec.whatwg.org/multipage/dnd.html#dndevents
  // According to
  // https://html.spec.whatwg.org/multipage/dnd.html#dom-datatransfer-setdragimage,
  // drag image is only allowed to be changed during dragstart event.
  data_transfer->SetAccessPolicy(AccessPolicy::kTypesReadable);

  if (drag_controller.StartDrag(*document_)) {
    return true;
  }

  // Drag was canned at the last minute - we owe the source a DRAGEND event
  DispatchDragSrcEvent(u"dragend", mouse_event);

  return false;
}

bool MouseEventManager::DragThresholdExceeded(
    const gfx::Point& drag_location_in_root_frame) const {
  const Frame* const frame = document_->GetFrame();
  if (!frame) {
    return false;
  }
  const gfx::Vector2d delta = event_handling_util::ConvertFromRootFrame(
                                  *frame, drag_location_in_root_frame) -
                              mouse_down_pos_;
  return std::abs(delta.x()) >= kDragThreshold ||
         std::abs(delta.y()) >= kDragThreshold;
}

DragController* MouseEventManager::GetDragController() const {
  Frame* const frame = document_->GetFrame();
  return frame ? &frame->GetFrameWidget().GetDragController() : nullptr;
}

bool MouseEventManager::HasDragSource() const {
  DragController* const drag_controller = GetDragController();
  return drag_controller && drag_controller->GetDragState().drag_src;
}

void MouseEventManager::ClearDragDataTransfer() {
  DragController* const drag_controller = GetDragController();
  if (!drag_controller) {
    return;
  }
  if (DataTransfer* const data_transfer =
          drag_controller->GetDragState().drag_data_transfer.Get()) {
    data_transfer->SetAccessPolicy(AccessPolicy::kNumb);
  }
}

void MouseEventManager::ResetDragSource() {
  // Check validity of drag source.
  if (!HasDragSource()) {
    return;
  }
  DragState& state = GetDragController()->GetDragState();
  // Only allow resetting the source if the frame requesting reset is above the
  // source's frame in the frame hierarchy. This way, unrelated frames can't
  // reset a drag state. One without a frame is invalid.
  const Frame* drag_src_frame = state.drag_src->GetDocument().GetFrame();
  if (drag_src_frame) {
    while (drag_src_frame && drag_src_frame != document_->GetFrame()) {
      drag_src_frame = drag_src_frame->Parent();
    }
    if (!drag_src_frame) {
      return;
    }
  }
  state.drag_src = nullptr;
}

WebInputEventResult MouseEventManager::DispatchDragEvent(
    std::u16string_view type,
    Node& drag_target,
    Node* related_target,
    const WebMouseEvent& event,
    DataTransfer& data_transfer) {
  Window* const window = document_->DefaultView();
  if (!window || !document_->GetLayoutView()) {
    return WebInputEventResult::kNotHandled;
  }

  // We should be setting relatedTarget correctly following the spec:
  // https://html.spec.whatwg.org/C/#dragevent
  // At the same time this should prevent exposing a node from another document.
  if (related_target &&
      &related_target->GetDocument() != &drag_target.GetDocument()) {
    related_target = nullptr;
  }

  const bool is_leave = type == u"dragleave";
  bindings::DragEventInit init;
  init.bubbles = true;
  init.cancelable = !is_leave && type != u"dragend";
  SetCoordinates(event, window, init);
  init.button = 0;
  init.buttons = MouseEvent::WebInputEventModifiersToButtons(event.modifiers);
  init.related_target = related_target;
  init.view = window;
  init.composed = true;
  // Per the DnD spec, these events have a default `dropEffect`.
  if (type == u"dragenter" || type == u"dragover") {
    data_transfer.SetDestinationOperationFromEffectAllowed();
  } else if (is_leave) {
    data_transfer.SetDestinationOperation(DragOperation::kNone);
  }
  init.data_transfer = &data_transfer;
  init.source_capabilities =
      window->GetInputDeviceCapabilities()->FiresTouchEvents(false);
  UIEventWithKeyState::SetFromWebInputEventModifiers(init, event.modifiers);

  DragEvent* const drag_event =
      bindings::MakeGarbageCollected<DragEvent>(std::u16string(type), init);
  drag_event->SetPlatformTimeStamp(event.time_stamp);
  drag_event->SetTrusted(true);
  const WebInputEventResult result = event_handling_util::ToWebInputEventResult(
      drag_target.DispatchEventWithResult(drag_event));
  // If the drop effect was overridden to none for a dragLeave, reset it to
  // an uninitialized state. In cases where a drag leaves a target, having
  // dropEffect explicitly set to none would be incorrect and may
  // cause unintended behavior when the dataTransfer object is reused.
  if (is_leave) {
    data_transfer.ResetDropEffect();
  }
  return result;
}

WebInputEventResult MouseEventManager::DispatchDragSrcEvent(
    std::u16string_view type,
    const WebMouseEvent& event) {
  const DragState& state = GetDragController()->GetDragState();
  return DispatchDragEvent(type, *state.drag_src, /*related_target=*/nullptr,
                           event, *state.drag_data_transfer);
}

void MouseEventManager::DragSourceEndedAt(const WebMouseEvent& event,
                                          DragOperation operation) {
  if (HasDragSource()) {
    GetDragController()
        ->GetDragState()
        .drag_data_transfer->SetDestinationOperation(operation);
    // The return value is ignored because dragend is not cancelable.
    DispatchDragSrcEvent(u"dragend", event);
  }
  ClearDragDataTransfer();
  ResetDragSource();
  // In case the drag was ended due to an escape key press we need to ensure
  // that consecutive mousemove events don't reinitiate the drag and drop.
  mouse_down_may_start_drag_ = false;
}

WebInputEventResult MouseEventManager::HandleMouseReleaseEvent(
    const WebMouseEvent& mouse_event,
    const HitTestResult& result) {
  document_->UpdateStyleAndLayout();
  const bool has_moved = gfx::ToFlooredPoint(mouse_event.position_in_widget) !=
                         drag_start_pos_in_root_frame_;
  return GetSelectionController(*document_)
                 .HandleMouseReleaseEvent(mouse_event, result, has_moved)
             ? WebInputEventResult::kHandledSystem
             : WebInputEventResult::kNotHandled;
}

void MouseEventManager::HandleMousePressEventUpdateStates(
    const WebMouseEvent& mouse_event) {
  mouse_pressed_ = true;
  SetLastKnownMousePosition(mouse_event);
  mouse_down_may_start_drag_ = false;
  if (const Frame* const frame = document_->GetFrame()) {
    mouse_down_pos_ = event_handling_util::ConvertFromRootFrame(
        *frame, gfx::ToFlooredPoint(mouse_event.position_in_widget));
  } else {
    InvalidateClick();
  }
  GetSelectionController(*document_).SetMouseDownMayStartSelect(false);
}

void MouseEventManager::HandleMouseReleaseEventUpdateStates() {
  // ClearDragHeuristicState().
  mouse_pressed_ = false;
  mouse_down_may_start_drag_ = false;
  InvalidateClick();
  GetSelectionController(*document_).SetMouseDownMayStartSelect(false);
}

void MouseEventManager::SetMouseDown(Element* element, int click_count) {
  mousedown_element_ = element;
  click_count_ = click_count;
}

void MouseEventManager::InvalidateClick() {
  SetMouseDown(/*element=*/nullptr, /*click_count=*/0);
}

void MouseEventManager::SetElementUnderMouse(Element* target,
                                             const WebMouseEvent& mouse_event) {
  Element* last_element_under_mouse = element_under_mouse_.Get();
  const bool original_last_element_under_mouse_removed =
      element_under_mouse_.IsOriginalRemoved();
  element_under_mouse_.Set(target);

  if (last_element_under_mouse &&
      &last_element_under_mouse->GetDocument() != document_.Get()) {
    last_element_under_mouse = nullptr;
  }

  MouseBoundaryDispatcher(*this, mouse_event)
      .SendBoundaryEvents(last_element_under_mouse,
                          original_last_element_under_mouse_removed, target);
}

void MouseEventManager::SetLastKnownMousePosition(
    const WebMouseEvent& mouse_event) {
  is_mouse_position_unknown_ =
      mouse_event.type == WebMouseEvent::Type::kMouseLeave;
  last_known_mouse_position_ = mouse_event.position_in_widget;
  last_known_mouse_screen_position_ = mouse_event.position_in_screen;
}

void MouseEventManager::MarkHoverStateDirty() {
  hover_state_dirty_ = true;
  if (Frame* const frame = document_->GetFrame();
      frame && !is_mouse_position_unknown_) {
    frame->GetPageAnimator().ScheduleHoverUpdate();
  }
}

void MouseEventManager::RecomputeMouseHoverStateIfNeeded() {
  // JS listeners for this fake mouse event could force a re-layout, which calls
  // `MarkHoverStateDirty()` and sets `hover_state_dirty_` back to `true`.
  if (!std::exchange(hover_state_dirty_, false) || is_mouse_position_unknown_) {
    return;
  }
  // Don't dispatch a synthetic mouse move event if the mouse cursor is not
  // visible to the user.
  const Frame* const frame = document_->GetFrame();
  if (!frame || !machine_cursor::IsVisibleTo(*frame)) {
    return;
  }
  // Don't dispatch a synthetic event if a drag is ongoing.
  if (HasDragSource()) {
    return;
  }
  // Blink takes no modifiers from the keyboard but on a Mac. No pointer lock
  // stops this here.
  WebMouseEvent fake_mouse_move_event;
  fake_mouse_move_event.modifiers = WebInputEvent::kRelativeMotionEvent;
  if (mouse_pressed_) {
    fake_mouse_move_event.button = WebPointerProperties::Button::kLeft;
    fake_mouse_move_event.modifiers |= WebInputEvent::kLeftButtonDown;
  }
  fake_mouse_move_event.time_stamp = base::TimeTicks::Now();
  fake_mouse_move_event.position_in_widget = last_known_mouse_position_;
  fake_mouse_move_event.position_in_screen = last_known_mouse_screen_position_;
  document_->EnsureEventHandler().HandleMouseMoveOrLeaveEvent(
      fake_mouse_move_event, /*coalesced_events=*/{}, /*predicted_events=*/{});
}

void MouseEventManager::NodeWillBeRemoved(Node& node) {
  element_under_mouse_.NodeWillBeRemoved(node);
  if (mousedown_element_ &&
      node.IsShadowIncludingInclusiveAncestorOf(
          event_handling_util::OriginatingNodeOf(*mousedown_element_))) {
    // We don't dispatch click events if the mousedown node is removed
    // before a mouseup event. It is compatible with IE and Firefox.
    mousedown_element_ = nullptr;
  }
  if (mouse_press_node_ &&
      node.IsShadowIncludingInclusiveAncestorOf(
          event_handling_util::OriginatingNodeOf(*mouse_press_node_))) {
    // If the mouse_press_node_ is removed, we should dispatch future default
    // keyboard actions (i.e. scrolling) to the still connected parent.
    mouse_press_node_ = node.ParentNode();
  }
}

void MouseEventManager::PseudoElementWillBeRemoved(
    PseudoElement& pseudo_element,
    Element& parent) {
  element_under_mouse_.PseudoElementWillBeRemoved(pseudo_element, parent);
  if (mousedown_element_.Get() == &pseudo_element) {
    mousedown_element_ = &parent;
  }
  if (mouse_press_node_.Get() == &pseudo_element) {
    mouse_press_node_ = &parent;
  }
}

}  // namespace mitto
