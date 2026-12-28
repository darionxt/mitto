// Copyright (C) 2007, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2008 Google Inc.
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
// Upstream: third_party/blink/renderer/core/page/drag_controller.cc

#include "mitto/dom/drag_controller.h"

#include <optional>
#include <string>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/data_object.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/frame_widget.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/svg_image_element.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point.h"
#include "url/gurl.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

using AccessPolicy = DataTransfer::DataTransferAccessPolicy;

WebMouseEvent CreateMouseEvent(const DragData& drag_data) {
  WebMouseEvent event;
  event.type = WebMouseEvent::Type::kMouseMove;
  event.modifiers = drag_data.modifiers;
  event.time_stamp = base::TimeTicks::Now();
  event.position_in_widget = drag_data.client_position;
  event.position_in_screen = drag_data.global_position;
  event.button = WebPointerProperties::Button::kLeft;
  return event;
}

// CreateDraggingDataTransfer() with SetSourceEffectAllowedForDragData(): what
// the source wrote into effectAllowed does not come along, only what it allows.
DataTransfer* CreateDraggingDataTransfer(AccessPolicy policy,
                                         const DragData& drag_data) {
  DataTransfer* const data_transfer = DataTransfer::Create(
      DataTransfer::kDragAndDrop, policy, drag_data.platform_data);
  data_transfer->SetSourceOperation(drag_data.source_operation_mask);
  return data_transfer;
}

DragOperation DefaultOperationForDrag(DragOperationsMask src_op_mask) {
  // This is designed to match IE's operation fallback for the case where
  // the page calls preventDefault() in a drag event but doesn't set dropEffect.
  if (src_op_mask == kDragOperationEvery) {
    return DragOperation::kCopy;
  }
  if (src_op_mask & kDragOperationMove) {
    return DragOperation::kMove;
  }
  if (src_op_mask & kDragOperationCopy) {
    return DragOperation::kCopy;
  }
  if (src_op_mask & kDragOperationLink) {
    return DragOperation::kLink;
  }
  return DragOperation::kNone;
}

bool SelectTextInsteadOfDrag(const Node& node) {
  if (!node.IsTextNode()) {
    return false;
  }

  // Editable elements loose their draggability,
  // see https://github.com/whatwg/html/issues/3114.
  if (IsEditable(node)) {
    return true;
  }

  for (const Node* ancestor = &node; ancestor;
       ancestor = ancestor->ParentNode()) {
    if (ancestor->IsElementNode() &&
        static_cast<const Element*>(ancestor)->IsHTMLElement() &&
        static_cast<const HTMLElement*>(ancestor)->Draggable()) {
      return false;
    }
  }

  return CanStartSelection(node);
}

// HTMLAnchorElementBase::IsLiveLink() of an <a>.
bool IsLiveAnchor(const Node& node) {
  return IsHTMLElementNamed(node, u"a") && !IsEditable(node) &&
         pseudo_class_state::IsLink(static_cast<const Element&>(node));
}

// HitTestResult::AbsoluteLinkURL(): what the link around `node` leads to, or
// empty without one.
GURL AbsoluteLinkUrl(Node& node) {
  const Element* const link = event_handling_util::EnclosingLinkOf(node);
  if (!link) {
    return GURL();
  }
  const std::u16string* href = link->FindAttribute(u"href");
  if (!href) {
    href = link->FindAttribute(QualifiedName{
        .local_name = u"href", .namespace_uri = html_names::kXlinkNamespace});
  }
  return href ? link->GetDocument().CompleteUrl(*href) : GURL();
}

// HitTestResult::AbsoluteImageURL() of the image that is dragged, or empty for
// one without a source.
GURL AbsoluteImageUrl(const Element& element) {
  std::optional<std::u16string> url;
  if (element.HasHTMLTagName(u"img")) {
    url = static_cast<const HTMLImageElement&>(element).ImageSourceURL();
  } else if (element.NamespaceURI() == html_names::kSvgNamespace) {
    if (element.LocalName() == u"image") {
      url = static_cast<const SVGImageElement&>(element).ImageSourceURL();
    }
  } else if (const std::u16string* const attribute = element.FindAttribute(
                 element.HasHTMLTagName(u"object") ? u"data" : u"src")) {
    url = *attribute;
  }
  return url && !url->empty() ? element.GetDocument().CompleteUrl(*url)
                              : GURL();
}

bool CanDragImage(const Element& element) {
  const LayoutObject* const layout_object = element.GetLayoutObject();
  if (!layout_object || !layout_object->IsLayoutImage()) {
    return false;
  }
  const LayoutImageResource* const image_resource =
      static_cast<const LayoutImage*>(layout_object)->ImageResource();
  return image_resource && image_resource->CachedImage() &&
         !image_resource->ErrorOccurred() && image_resource->HasImage();
}

// PrepareDataTransferForImageDrag().
void PrepareDataTransferForImageDrag(DataTransfer& data_transfer,
                                     Element& element,
                                     const GURL& link_url,
                                     const GURL& image_url) {
  Document& document = element.GetDocument();
  document.UpdateStyleAndLayoutTree();
  if (IsRichlyEditable(element)) {
    document.EnsureFrameSelection().SetSelection(
        SelectionInDomTree{.anchor = Position::InParentBeforeNode(element),
                           .focus = Position::InParentAfterNode(element)},
        SelectionFocus::kSet);
  }
  data_transfer.DeclareAndWriteDragImage(element, link_url, image_url);
}

}  // namespace

DragState::DragState() = default;

DragState::~DragState() = default;

void DragState::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(drag_src);
  visitor->Trace(drag_data_transfer);
}

DragController::DragController() = default;

DragController::~DragController() = default;

void DragController::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_under_mouse_);
  visitor->Trace(drag_initiator_);
  visitor->Trace(context_);
  visitor->Trace(drag_state_);
  visitor->Trace(edit_drag_);
}

// static
Node* DragController::DraggableNode(Node& start_node,
                                    const gfx::Point& drag_origin,
                                    DragSourceAction& drag_type) {
  const FrameSelection* const selection =
      start_node.GetDocument().ExistingFrameSelection();
  if (selection && selection->Contains(drag_origin)) {
    drag_type = DragSourceAction::kSelection;
    return &start_node;
  }
  drag_type = DragSourceAction::kNone;

  for (const LayoutObject* layout_object = start_node.GetLayoutObject();
       layout_object; layout_object = layout_object->Parent()) {
    Node* const node = layout_object->NonPseudoNode();
    if (!node) {
      // Anonymous layout blocks don't correspond to actual DOM nodes, so we
      // skip over them for the purposes of finding a draggable node.
      continue;
    }
    if (SelectTextInsteadOfDrag(*node)) {
      // We have a click in an unselected, selectable text that is not
      // draggable... so we want to start the selection process instead
      // of looking for a parent to try to drag.
      return nullptr;
    }
    if (!node->IsElementNode()) {
      continue;
    }
    const EUserDrag drag_mode = layout_object->Style().UserDrag();
    if (drag_mode == EUserDrag::kNone) {
      continue;
    }
    // Even if the image is part of a selection, we always only drag the image
    // in this case.
    if (layout_object->IsImage()) {
      drag_type = DragSourceAction::kImage;
      return node;
    }
    // Other draggable elements are considered unselectable.
    if (drag_mode == EUserDrag::kElement) {
      drag_type = DragSourceAction::kDHTML;
      return node;
    }
    if (IsLiveAnchor(*node)) {
      drag_type = DragSourceAction::kLink;
      return node;
    }
  }
  // Nothing under the cursor is considered draggable, so we bail out.
  return nullptr;
}

DragState& DragController::GetDragState() {
  if (!drag_state_) {
    drag_state_ = bindings::MakeGarbageCollected<DragState>();
  }
  return *drag_state_;
}

bool DragController::PopulateDragDataTransfer(Document& source,
                                              const gfx::Point& drag_origin) {
  DragState& state = GetDragState();
  DCHECK(state.drag_type != DragSourceAction::kNone);
  state.lacks_markup = false;
  Window* const window = source.DefaultView();
  source.UpdateStyleAndLayout();
  const LayoutView* const view = source.GetLayoutView();
  if (!window || !view) {
    return false;
  }

  const HitTestLocation location{PhysicalOffset(drag_origin)};
  HitTestResult hit_test_result(
      HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
      location);
  HitTestView(*view, location, hit_test_result);
  Node* const hit_inner_node = hit_test_result.InnerNode();
  if (!hit_inner_node ||
      !state.drag_src->IsShadowIncludingInclusiveAncestorOf(*hit_inner_node)) {
    // The original node being dragged isn't under the drag origin anymore...
    // maybe it was hidden or moved out from under the cursor. Regardless, we
    // don't want to start a drag on something that's not actually under the
    // drag origin.
    return false;
  }
  const GURL link_url = AbsoluteLinkUrl(*hit_inner_node);

  DataTransfer& data_transfer = *state.drag_data_transfer;
  Node& node = *state.drag_src;

  if (IsLiveAnchor(node) && !link_url.is_empty()) {
    data_transfer.WriteUrl(node, link_url);
  }

  // Validate that the drag source has the data required to start a drag of
  // their type.
  switch (state.drag_type) {
    case DragSourceAction::kNone:
      return false;
    case DragSourceAction::kSelection: {
      const FrameSelection& selection = source.EnsureFrameSelection();
      data_transfer.WriteSelection(selection);
      state.lacks_markup = !EnclosingTextControl(
          selection.ComputeVisibleSelectionInDomTree().Start());
      break;
    }
    case DragSourceAction::kImage: {
      auto& element = static_cast<Element&>(node);
      const GURL image_url = AbsoluteImageUrl(element);
      if (image_url.is_empty() || !CanDragImage(element)) {
        return false;
      }
      PrepareDataTransferForImageDrag(data_transfer, element, link_url,
                                      image_url);
      break;
    }
    case DragSourceAction::kLink:
      if (link_url.is_empty()) {
        return false;
      }
      break;
    case DragSourceAction::kDHTML:
      if (!node.GetLayoutObject()) {
        return false;
      }
      break;
  }

  // Observe context related to source to allow dropping drag_state_ when the
  // Document goes away.
  SetExecutionContext(*window);
  return true;
}

bool DragController::StartDrag(Document& source) {
  Window* const window = source.DefaultView();
  Frame* const frame = window ? window->GetFrame() : nullptr;
  if (!frame || !source.GetLayoutView()) {
    return false;
  }
  drag_initiator_ = window;
  SetExecutionContext(*window);
  DataTransfer& data_transfer = *GetDragState().drag_data_transfer;
  frame->GetFrameWidget().StartDragging(*frame, *data_transfer.GetDataObject(),
                                        data_transfer.SourceOperation());
  return true;
}

void DragController::DragEnded() {
  drag_initiator_ = nullptr;
  edit_drag_.ClearCaret();
}

DragOperation DragController::DragEnteredOrUpdated(
    const DragData& drag_data,
    Document& local_root,
    Document* document_under_mouse) {
  MouseMovedIntoDocument(document_under_mouse);
  DragOperation operation = DragOperation::kNone;
  document_is_handling_drag_ =
      TryDocumentDrag(drag_data, operation, local_root);
  return operation;
}

void DragController::DragExited(const DragData& drag_data,
                                Document& local_root) {
  DataTransfer* const data_transfer =
      CreateDraggingDataTransfer(AccessPolicy::kTypesReadable, drag_data);
  local_root.EnsureEventHandler().CancelDragAndDrop(CreateMouseEvent(drag_data),
                                                    *data_transfer);
  // invalidate clipboard here for security
  data_transfer->SetAccessPolicy(AccessPolicy::kNumb);
  MouseMovedIntoDocument(nullptr);
}

void DragController::PerformDrop(const DragData& drag_data,
                                 Document& local_root,
                                 Document* document_under_mouse,
                                 DragOperation operation) {
  if (document_under_mouse) {
    if (Frame* const frame = document_under_mouse->GetFrame()) {
      frame->NotifyUserActivation();
    }
  }
  bool prevented_default = false;
  if (document_is_handling_drag_) {
    DataTransfer* const data_transfer =
        CreateDraggingDataTransfer(AccessPolicy::kReadable, drag_data);
    data_transfer->SetDestinationOperation(operation);
    prevented_default = local_root.EnsureEventHandler().PerformDragAndDrop(
                            CreateMouseEvent(drag_data), *data_transfer) !=
                        WebInputEventResult::kNotHandled;
    // Invalidate clipboard here for security.
    data_transfer->SetAccessPolicy(AccessPolicy::kNumb);
  }
  // A URL that no text takes opens no page, as the drag began in this one.
  if (!prevented_default && document_under_mouse &&
      document_under_mouse->GetFrame()) {
    RunInWindowContext(document_under_mouse->DefaultView(), [&] {
      edit_drag_.Drop(drag_data, *document_under_mouse, drag_initiator_.Get(),
                      GetDragState());
    });
  }
  MouseMovedIntoDocument(nullptr);
}

bool DragController::TryDocumentDrag(const DragData& drag_data,
                                     DragOperation& operation,
                                     Document& local_root) {
  if (!document_under_mouse_) {
    return false;
  }

  // This is the renderer-side check for https://crbug.com/59081 to prevent
  // drags between cross-origin frames within the same page. The browser process
  // has already filtered out those to a frame of another process.
  const Window* const window = document_under_mouse_->DefaultView();
  if (!window ||
      (drag_initiator_ && !Window::CanAccess(*window, *drag_initiator_))) {
    return false;
  }

  const bool is_handling_drag = TryDHTMLDrag(drag_data, operation, local_root);
  // Do not continue if document_under_mouse_ has been reset by a listener of
  // the drag, or shows nowhere any more.
  if (!document_under_mouse_ || !document_under_mouse_->GetFrame()) {
    return false;
  }
  if (is_handling_drag) {
    edit_drag_.ClearCaret();
    return true;
  }
  bool takes_drop = false;
  RunInWindowContext(document_under_mouse_->DefaultView(), [&] {
    takes_drop = edit_drag_.Update(drag_data, *document_under_mouse_,
                                   drag_initiator_.Get(), operation);
  });
  return takes_drop;
}

void DragController::MouseMovedIntoDocument(Document* document) {
  if (document_under_mouse_.Get() == document) {
    return;
  }
  document_under_mouse_ = document;
  edit_drag_.ClearCaret();
}

// static
bool DragController::TryDHTMLDrag(const DragData& drag_data,
                                  DragOperation& operation,
                                  Document& local_root) {
  DataTransfer* const data_transfer =
      CreateDraggingDataTransfer(AccessPolicy::kTypesReadable, drag_data);
  const DragOperationsMask src_op_mask = drag_data.source_operation_mask;
  const WebInputEventResult result =
      local_root.EnsureEventHandler().UpdateDragAndDrop(
          CreateMouseEvent(drag_data), *data_transfer);
  if (result == WebInputEventResult::kNotHandled) {
    // invalidate clipboard here for security
    data_transfer->SetAccessPolicy(AccessPolicy::kNumb);
    return false;
  }

  if (!data_transfer->DropEffectIsInitialized()) {
    operation = DefaultOperationForDrag(src_op_mask);
  } else {
    operation = data_transfer->DestinationOperation();
    if (!(src_op_mask & static_cast<DragOperationsMask>(operation))) {
      // The element picked an operation which is not supported by the source.
      operation = DragOperation::kNone;
    }
  }

  // invalidate clipboard here for security
  data_transfer->SetAccessPolicy(AccessPolicy::kNumb);
  return true;
}

void DragController::SetExecutionContext(Window& window) {
  if (context_.Get() == &window || !window.HasContext()) {
    return;
  }
  context_ = &window;
  // ContextDestroyed().
  window.AddContextDestroyedCallback(base::BindOnce(
      [](cppgc::WeakPersistent<DragController> controller,
         cppgc::WeakPersistent<Window> window) {
        if (controller && controller->context_.Get() == window.Get()) {
          controller->context_ = nullptr;
          controller->drag_state_ = nullptr;
        }
      },
      cppgc::WeakPersistent<DragController>(this),
      cppgc::WeakPersistent<Window>(&window)));
}

}  // namespace mitto
