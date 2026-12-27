// Copyright (C) 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2008 Google Inc.
// Copyright (C) 2011 Google Inc.
// Copyright (C) 2007 Apple Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2008, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2006, 2007, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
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
// What the text of a document does by itself with a drag over it that the page
// leaves to the browser: a text field or an editing host takes the drop at the
// place under the mouse, and the selection that was dragged moves there, unless
// Control copies it. Blink's DragController and DragCaret have this.
//
// Upstream: third_party/blink/renderer/core/page/drag_controller.h
// Upstream: third_party/blink/renderer/core/page/drag_controller.cc
// Upstream: third_party/blink/renderer/core/editing/drag_caret.h
// Upstream: third_party/blink/renderer/core/editing/drag_caret.cc
// Upstream: third_party/blink/renderer/core/editing/editor.cc

#ifndef MITTO_DOM_EDIT_DRAG_H_
#define MITTO_DOM_EDIT_DRAG_H_

#include "mitto/dom/drag_operation.h"
#include "mitto/dom/position.h"
#include "mitto/dom/stored_position.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class DragState;
class Window;
struct DragData;

class EditDrag final {
  CPPGC_DISALLOW_NEW();

 public:
  EditDrag();
  EditDrag(const EditDrag&) = delete;
  EditDrag& operator=(const EditDrag&) = delete;
  ~EditDrag();

  void Trace(cppgc::Visitor* visitor) const;

  // The mouse is with the drag over `document`, which a frame shows, and the
  // page has not taken it. Whether the text there takes a drop, whose place is
  // kept and whose `operation` is set. The drag began in `drag_initiator`, or
  // for null in another process. V8 is in the document's context.
  bool Update(const DragData& drag_data,
              Document& document,
              const Window* drag_initiator,
              DragOperation& operation);
  // Forgets the place, as the drag is elsewhere or over.
  void ClearCaret();
  // Drops there. What `state` drags may leave the document by that, and its
  // editing host then stands for it.
  void Drop(const DragData& drag_data,
            Document& document,
            const Window* drag_initiator,
            DragState& state);

 private:
  // The place, or null for none and once its node is out of the document.
  PositionWithAffinity CaretPosition() const;

  StoredPosition caret_;
  TextAffinity caret_affinity_ = TextAffinity::kDefault;
};

}  // namespace mitto

#endif  // MITTO_DOM_EDIT_DRAG_H_
