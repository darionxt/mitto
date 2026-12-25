// Copyright (C) 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nuanti Ltd.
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

#include "mitto/dom/focus_controller.h"

#include <initializer_list>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/window.h"

namespace mitto {
namespace {

// The document that `frame` shows, as Blink's LocalFrame::View() is there
// for one, or null, as for a frame that its element's removal detached: its
// window has lost it, though the frame itself stays until the task ends.
Document* DocumentOf(const Frame* frame) {
  Window* const window = frame ? frame->DomWindow() : nullptr;
  return window && window->GetFrame() == frame && window->HasDocument()
             ? &window->GetDocument()
             : nullptr;
}

// What Blink's DispatchEvent() of an Event::Create() at a window does: a
// trusted event that does not bubble and can't be canceled.
void DispatchWindowEvent(Window& window, const std::u16string& type) {
  Event* const event = Event::Create(type, bindings::EventInit());
  event->SetTrusted(true);
  window.DispatchEvent(event);
}

// DispatchFocusEvent() of focus_controller.cc: `focused_element` hears that
// it has the focus again, as the page got it back, while it keeps it.
void DispatchFocusEvent(const Document& document, Element& focused_element) {
  focused_element.DispatchFocusEvent(nullptr, FocusType::kPage);
  if (&focused_element == document.FocusedElement()) {
    focused_element.DispatchFocusInEvent(u"focusin", nullptr, FocusType::kPage);
    if (&focused_element == document.FocusedElement()) {
      focused_element.DispatchFocusInEvent(u"DOMFocusIn", nullptr,
                                           FocusType::kPage);
    }
  }
}

}  // namespace

FocusController::FocusController(Frame& top)
    : top_(top), focused_frame_(top.GetWeakPtr()) {}

FocusController::~FocusController() = default;

Frame* FocusController::FocusedFrame() const {
  return focused_frame_.get();
}

Frame& FocusController::FocusedOrMainFrame() const {
  if (Frame* const frame = FocusedFrame()) {
    return *frame;
  }
  return *top_;
}

void FocusController::SetFocusedFrame(Frame* frame) {
  if (focused_frame_.get() == frame || (is_changing_focused_frame_ && frame)) {
    return;
  }
  is_changing_focused_frame_ = true;
  // FocusResetEvent, and the fenced frames that Blink's first steps are for,
  // are not in Chrome 157.
  const base::WeakPtr<Frame> old_frame = focused_frame_;
  focused_frame_ = frame ? frame->GetWeakPtr() : base::WeakPtr<Frame>();
  const base::WeakPtr<Frame> new_frame = focused_frame_;
  // FrameSelection::FocusedOrActiveStateChanged(): the focused element of each
  // document stays the same, but matches :focus only while its frame has the
  // focus.
  for (const Frame* const changed : {old_frame.get(), new_frame.get()}) {
    if (Document* const document = DocumentOf(changed)) {
      if (Element* const focused_element = document->FocusedElement()) {
        focused_element->FocusStateChanged();
      }
    }
  }
  if (DocumentOf(old_frame.get())) {
    DispatchWindowEvent(*old_frame->DomWindow(), u"blur");
  }
  // The window of `frame` hears of it even if that event's listeners have
  // moved the focus again, as in Blink, but not once they took it away.
  if (DocumentOf(new_frame.get()) && IsFocused()) {
    DispatchWindowEvent(*new_frame->DomWindow(), u"focus");
  }
  is_changing_focused_frame_ = false;
}

void FocusController::RestoreFocusedFrame(Frame* frame) {
  focused_frame_ = frame ? frame->GetWeakPtr() : base::WeakPtr<Frame>();
}

void FocusController::FocusDocumentView(Frame* frame) {
  if (focused_frame_.get() == frame) {
    return;
  }
  if (Document* const document = DocumentOf(focused_frame_.get())) {
    if (document->FocusedElement()) {
      document->ClearFocusedElement();
    }
  }
  const base::WeakPtr<Frame> new_focused_frame =
      frame ? frame->GetWeakPtr() : base::WeakPtr<Frame>();
  if (Document* const document = DocumentOf(frame)) {
    if (Element* const focused_element = document->FocusedElement()) {
      DispatchFocusEvent(*document, *focused_element);
    }
  }
  // The blur and focus listeners may have taken the frame away, or its
  // document.
  if (frame && (!new_focused_frame || !DocumentOf(frame))) {
    return;
  }
  SetFocusedFrame(frame);
}

bool FocusController::IsDocumentFocused(const Document& document) const {
  if (!IsActive() || !focused_frame_ || !IsFocused()) {
    return false;
  }
  const Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  return frame && focused_frame_->IsDescendantOf(*frame);
}

bool FocusController::FrameIsFocused(const Frame& frame) const {
  return focused_frame_.get() == &frame && IsFocused() && IsActive();
}

bool FocusController::SetFocusedElement(Element* element,
                                        Frame* new_focused_frame) {
  return SetFocusedElement(
      element, new_focused_frame,
      FocusParams(SelectionBehaviorOnFocus::kNone, FocusType::kNone));
}

bool FocusController::SetFocusedElement(Element* element,
                                        Frame* new_focused_frame,
                                        const FocusParams& params) {
  Document* const old_document = DocumentOf(FocusedFrame());
  Element* const old_focused_element =
      old_document ? old_document->FocusedElement() : nullptr;
  if (element && old_focused_element == element) {
    return true;
  }
  // RelinquishesEditingFocus() holds for every element of a document of a
  // frame, which is the only kind whose element has the focus.
  Document* new_document = nullptr;
  if (element) {
    new_document = &element->GetDocument();
  } else {
    new_document = DocumentOf(new_focused_frame);
  }
  if (new_document && old_document == new_document &&
      new_document->FocusedElement() == element) {
    return true;
  }
  const base::WeakPtr<Frame> held_frame = new_focused_frame
                                              ? new_focused_frame->GetWeakPtr()
                                              : base::WeakPtr<Frame>();
  if (old_document && old_document != new_document) {
    old_document->ClearFocusedElement();
  }
  // A blur listener may have taken the frame away.
  if (new_focused_frame && !DocumentOf(held_frame.get())) {
    SetFocusedFrame(nullptr);
    return false;
  }
  SetFocusedFrame(new_focused_frame);
  if (new_document) {
    return new_document->SetFocusedElement(element, params);
  }
  return true;
}

void FocusController::FrameDetached(const Frame& detached_frame) {
  if (&detached_frame == focused_frame_.get()) {
    SetFocusedFrame(nullptr);
  }
}

HTMLFrameOwnerElement* FocusController::FocusedFrameOwnerElement(
    const Frame& current_frame) const {
  for (Frame* frame = focused_frame_.get(); frame; frame = frame->Parent()) {
    if (frame->Parent() == &current_frame) {
      return frame->Owner();
    }
  }
  return nullptr;
}

}  // namespace mitto
