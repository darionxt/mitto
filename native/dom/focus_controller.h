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
//
// Which frame of a window's tree has the focus, as Blink's FocusController
// keeps it for a Page: the frame whose document's focused element, or whose
// viewport, the focus is on, and the moves of the focus from one frame to
// another, with the focus and blur events of their windows.
//
// A Page is a tab in front of a window that has the focus, so the page is
// always focused and active, as Blink's IsFocused() and IsActive() are once
// the browser has said so. Its top-level frame has the focus from the start,
// which no event tells, as a page that loads in a tab in front of a focused
// window has it. A window that a page opens is focused too, a Known Gap of
// window.open(), as Chrome gives the focus to the new window and takes it from
// the old one.
//
// Upstream: third_party/blink/renderer/core/page/focus_controller.h
// Upstream: third_party/blink/renderer/core/page/focus_controller.cc

#ifndef MITTO_DOM_FOCUS_CONTROLLER_H_
#define MITTO_DOM_FOCUS_CONTROLLER_H_

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "mitto/dom/focus_params.h"

namespace mitto {

class Document;
class Element;
class Frame;
class HTMLFrameOwnerElement;
class InputDeviceCapabilities;

class FocusController {
 public:
  // The controller of `top`'s tree, which `top` holds, with `top` focused.
  explicit FocusController(Frame& top);
  FocusController(const FocusController&) = delete;
  FocusController& operator=(const FocusController&) = delete;
  ~FocusController();

  // The frame that has the focus, or null for none, as once it was taken
  // away with its element or its frame.
  Frame* FocusedFrame() const;
  // That frame, or else the top-level one.
  Frame& FocusedOrMainFrame() const;
  // Gives `frame` the focus, or takes it from every frame for null, with a
  // blur event at the window of the frame that had it and a focus event at
  // that of `frame`. A frame whose window shows no document hears nothing.
  void SetFocusedFrame(Frame* frame);
  // The top-level frame has the document of a page again that the back/forward
  // cache kept, and `frame`, the one that had the focus as the page was left,
  // or null if none had, has it with no event: Blink's Page, which has a
  // controller of its own, keeps it all the while.
  void RestoreFocusedFrame(Frame* frame);
  // window.focus()'s move: the element that has the focus in the document of
  // the frame that has it loses it, with its events; the element that has the
  // focus in `frame`'s document, if any, hears that it has it again, as the
  // page had lost it; then `frame` has the focus.
  void FocusDocumentView(Frame* frame);
  // Whether `document`'s frame has the focus, or one of its descendants,
  // which document.hasFocus() reads.
  bool IsDocumentFocused(const Document& document) const;
  // FrameSelection::FrameIsFocusedAndActive(): whether `frame` has the
  // focus, which :focus and :focus-visible match in.
  bool FrameIsFocused(const Frame& frame) const;
  // Whether the page has the focus, and whether its window is the active one.
  bool IsFocused() const { return true; }
  bool IsActive() const { return true; }

  // Moves the focus to `element`, in `new_focused_frame`'s document, or to
  // that document's viewport for null: the document that had it loses it if
  // it is another one, the frame has the focus, and its document's focused
  // element is `element`. False if the move did not happen as asked, as a
  // listener of an event that it fired moved the focus elsewhere.
  bool SetFocusedElement(Element* element, Frame* new_focused_frame);
  bool SetFocusedElement(Element* element,
                         Frame* new_focused_frame,
                         const FocusParams& params);

  // Blink's AdvanceFocus(): sequential focus navigation, the Tab key's move
  // in the direction of `type`, kForward or kBackward, from the starting
  // point of the document of the frame that has the focus, or for
  // `initial_focus` from the start or the end of that document, as the
  // browser gives the page the focus by its Tab key. Past the last element,
  // or before the first, the focus leaves the page's elements and no frame
  // has it, as Chrome's browser takes it for its own controls; on the
  // browser's own move into the page it wraps around. False if no element
  // could have it. `source_capabilities` is that of the key, for the focus
  // events.
  bool AdvanceFocus(FocusType type,
                    bool initial_focus = false,
                    InputDeviceCapabilities* source_capabilities = nullptr);
  // Blink's SetInitialFocus(): the browser's move into the page.
  void SetInitialFocus(FocusType type);
  // The tabindex that sequential navigation orders an element by: that of
  // its attribute, or 0 for a host, a slot, a reading-flow container or item or
  // an invoker of an open popover that is a scope of its own, or else 0 for one
  // that can have the focus and -1 for one that can't.
  static int AdjustedTabIndex(const Element& element);
  // The owner of the scope that an element is in by its slot or its layout: the
  // slot that takes it or an ancestor of it, or the reading-flow container or
  // item around it, whichever is nearest, or null for neither.
  static Element* FindScopeOwnerSlotOrReadingFlowContainer(
      const Element& current);
  // FindFocusableElementForImeAutofillAndTesting(), after a style update: the
  // element that sequential navigation in `type`'s direction, forward or
  // backward, reaches from `element`, or null past the end.
  static Element* FindFocusableElementForTesting(FocusType type,
                                                 Element& element);

  // A frame of the tree has gone: if it had the focus, no frame has it.
  void FrameDetached(const Frame& detached_frame);
  // The element of the child of `current_frame` whose tree holds the frame
  // that has the focus, which is then `current_frame`'s document's focused
  // area: what activeElement gives while the focus is in a frame inside it.
  HTMLFrameOwnerElement* FocusedFrameOwnerElement(
      const Frame& current_frame) const;

 private:
  bool AdvanceFocusInDocumentOrder(
      Frame* frame,
      Element* start,
      FocusType type,
      bool initial_focus,
      InputDeviceCapabilities* source_capabilities);

  const raw_ref<Frame> top_;
  base::WeakPtr<Frame> focused_frame_;
  bool is_changing_focused_frame_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_FOCUS_CONTROLLER_H_
