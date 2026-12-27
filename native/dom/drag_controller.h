// Copyright (C) 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2008 Google Inc.
// Copyright (C) 2011 Google Inc.
// Copyright (C) 2007 Apple Inc.  All rights reserved.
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
// Drag and drop of a window: what a drag of the mouse takes along, how it
// starts, and what the document under the mouse makes of it. Windows moves it,
// and the browser process tells the page of that: FrameWidget and SystemDrag do
// both here. What a text field or an editing host does with a drop by itself is
// EditDrag's.
//
// Upstream: third_party/blink/renderer/core/page/drag_controller.h
// Upstream: third_party/blink/renderer/core/page/drag_controller.cc
// Upstream: third_party/blink/renderer/core/page/drag_state.h
// Upstream: third_party/blink/renderer/core/page/drag_data.h

#ifndef MITTO_DOM_DRAG_CONTROLLER_H_
#define MITTO_DOM_DRAG_CONTROLLER_H_

#include <stdint.h>

#include "base/memory/stack_allocated.h"
#include "mitto/dom/drag_operation.h"
#include "mitto/dom/edit_drag.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DataObject;
class DataTransfer;
class Document;
class Node;
class Window;

// Blink's DragSourceAction: what is dragged.
enum class DragSourceAction : uint8_t {
  kNone,
  // An element that is draggable, for which a page says what it takes along.
  kDHTML,
  kImage,
  kLink,
  kSelection,
};

class DragState final : public cppgc::GarbageCollected<DragState> {
 public:
  DragState();
  DragState(const DragState&) = delete;
  DragState& operator=(const DragState&) = delete;
  ~DragState();

  void Trace(cppgc::Visitor* visitor) const;

  // Element that may be a drag source, for the current mouse gesture.
  cppgc::Member<Node> drag_src;
  DragSourceAction drag_type = DragSourceAction::kNone;
  // Whether Chrome's DataTransfer has the markup of a selection too, a Known
  // Gap, so that its text does not count as a link where it is a URL.
  bool lacks_markup = false;
  // Used on only the source side of dragging.
  cppgc::Member<DataTransfer> drag_data_transfer;
};

// What comes to the page under the mouse.
struct DragData {
  STACK_ALLOCATED();

 public:
  DataObject* platform_data = nullptr;
  // As those of a WebMouseEvent.
  gfx::PointF client_position;
  gfx::PointF global_position;
  DragOperationsMask source_operation_mask = kDragOperationNone;
  // The bits of WebInputEvent::Modifiers.
  uint32_t modifiers = 0;
};

class DragController final : public cppgc::GarbageCollected<DragController> {
 public:
  DragController();
  DragController(const DragController&) = delete;
  DragController& operator=(const DragController&) = delete;
  ~DragController();

  void Trace(cppgc::Visitor* visitor) const;

  // What a drag takes that began on `start_node`, at `drag_origin` in the
  // viewport of its document, whose layout is up to date: `start_node` itself
  // for the selection there, or the nearest image, draggable element or link
  // around it, with its kind in `drag_type`. Null where the drag selects text
  // instead. Windows waits for nothing before it drags a selection.
  static Node* DraggableNode(Node& start_node,
                             const gfx::Point& drag_origin,
                             DragSourceAction& drag_type);

  DragState& GetDragState();

  // Fills the DataTransfer of the state for a drag in `source`. False if there
  // is nothing to drag at `drag_origin` any more.
  bool PopulateDragDataTransfer(Document& source,
                                const gfx::Point& drag_origin);
  // Hands the drag to the window's widget, or gives false for a document that
  // shows nowhere.
  bool StartDrag(Document& source);
  void DragEnded();

  // The mouse is with the drag over `document_under_mouse`, which may be null,
  // in the process of `local_root`, whose viewport `drag_data` is in. What a
  // drop there would do.
  DragOperation DragEnteredOrUpdated(const DragData& drag_data,
                                     Document& local_root,
                                     Document* document_under_mouse);
  void DragExited(const DragData& drag_data, Document& local_root);
  void PerformDrop(const DragData& drag_data,
                   Document& local_root,
                   Document* document_under_mouse,
                   DragOperation operation);

 private:
  bool TryDocumentDrag(const DragData& drag_data,
                       DragOperation& operation,
                       Document& local_root);
  static bool TryDHTMLDrag(const DragData& drag_data,
                           DragOperation& operation,
                           Document& local_root);
  void MouseMovedIntoDocument(Document* document);
  // Forgets the state with the context of `window`.
  void SetExecutionContext(Window& window);

  cppgc::Member<Document> document_under_mouse_;
  // The window that the drag began in.
  cppgc::Member<Window> drag_initiator_;
  cppgc::Member<Window> context_;
  cppgc::Member<DragState> drag_state_;
  EditDrag edit_drag_;
  // The page takes the drag, or the text under the mouse does by itself.
  bool document_is_handling_drag_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_DRAG_CONTROLLER_H_
