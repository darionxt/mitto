// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's dialog element: show(), showModal(), close() and
// requestClose() with their beforetoggle, toggle, cancel and close events, as
// Blink's HTMLDialogElement fires them, and the focus, which the dialog
// focusing steps move into it and close() gives back. A modal one matches
// :modal and makes the rest of its document inert, but puts nothing in a top
// layer, which a Page has none of. Escape asks its close watcher to close it,
// and no click outside closes it.
//
// Upstream: third_party/blink/renderer/core/html/html_dialog_element.h
// Upstream: third_party/blink/renderer/core/html/html_dialog_element.cc

#ifndef MITTO_DOM_HTML_DIALOG_ELEMENT_H_
#define MITTO_DOM_HTML_DIALOG_ELEMENT_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/dom/html_element.h"
#include "mitto/dom/pointer_event_factory.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CloseWatcher;
class ToggleEvent;

class HTMLDialogElement final : public HTMLElement {
 public:
  static HTMLDialogElement* Create(Document& document);

  explicit HTMLDialogElement(Document& document);
  ~HTMLDialogElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // Element's: a dialog can have the focus, which sequential navigation
  // gives it only for what makes any element focusable, such as a tabindex
  // that is not negative.
  FocusableState SupportsFocus() const override;
  bool IsKeyboardFocusable() const override;

  // The members of the interface.
  const std::u16string& ReturnValue() const { return return_value_; }
  void SetReturnValue(const std::u16string& value) { return_value_ = value; }
  std::u16string ClosedBy() const;
  void SetClosedBy(const std::u16string& value);
  void Show(bindings::ExceptionState& exception_state);
  void ShowModal(bindings::ExceptionState& exception_state);
  void Close(const std::optional<std::u16string>& return_value);
  void RequestClose(const std::optional<std::u16string>& return_value,
                    bindings::ExceptionState& exception_state);

  // What showModal(), close() and requestClose() do for `invoker`, the
  // element whose command runs them, or null, which their beforetoggle and
  // toggle events take as their source, as Blink's showModal(), close() and
  // RequestCloseInternal() take it. ShowModalInternal() throws nothing for a
  // null `exception_state`.
  void ShowModalInternal(Element* invoker,
                         bindings::ExceptionState* exception_state);
  void CloseInternal(const std::optional<std::u16string>& return_value,
                     Element* invoker);
  void RequestCloseInternal(const std::optional<std::u16string>& return_value,
                            Element* invoker);

  // HTMLElement's: the dialog commands, show-modal, close and request-close,
  // as Blink's, with its console messages for those that do nothing. A
  // command's return value is its button's value attribute.
  bool IsValidBuiltinCommand(HTMLElement& invoker,
                             CommandEventType command) override;
  bool HandleCommandInternal(HTMLElement& invoker,
                             CommandEventType command) override;

  // Blink's SetFocusForDialog(), the dialog focusing steps of a dialog that
  // shows as a popover: its focus delegate, or the dialog itself if it has
  // autofocus or no delegate, gets the focus, which a modal dialog that
  // can't have it takes from the document, and the autofocus candidates go.
  // The element that had the focus gets it back when the dialog closes.
  void SetFocusForDialog();

  // Blink's HandleDialogLightDismissForClick(): the mouse was clicked, going
  // down and up at the two targets, which asks the last dialog that opened to
  // close if both are outside it and closedby is any.
  static void HandleLightDismissForClick(
      const PointerEventFactory::PointerTarget& pointer_down_target,
      const PointerEventFactory::PointerTarget& pointer_up_target);

  // Whether it has the open attribute.
  bool IsOpen() const;
  // Whether showModal() opened it, which :modal matches, until close() or a
  // removal from its document, though the open attribute may go first.
  bool IsModal() const { return is_modal_; }
  // This also puts it in the top layer, or takes it out, and restyles what
  // the active modal dialog makes inert.
  void SetIsModal(bool is_modal);

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 private:
  // SetFocusForDialogLegacy(), the dialog focusing steps of show() and
  // showModal(), as DialogNewFocusBehavior is off: in the flat tree inside,
  // but for that of a dialog inside, the first element that has autofocus and
  // can have the focus gets it, or else the first that can, or else the
  // dialog, or no element if it can't either.
  void SetFocusForDialogLegacy();

  // The open dialog that the target is in, or null, as for one that is on the
  // backdrop of a modal dialog.
  static const HTMLDialogElement* FindNearestDialog(
      const PointerEventFactory::PointerTarget& target);

  enum class ClosedByState { kAny, kCloseRequest, kNone };

  ClosedByState ClosedByStateOf() const;
  // Blink's IsOpenAndActive(): open, connected and in an active document.
  bool IsOpenAndActive() const;
  // Document::IsActive(): a document of a window whose context the Page still
  // runs, which one that its frame left is not, as popovers have it.
  bool IsDocumentActive() const;
  // Fires beforetoggle, cancelable when opening, and returns false if that
  // was canceled or, when opening, the dialog opened meanwhile or a modal one
  // left its document. Otherwise queues toggle as Blink does: in a task of
  // the DOM manipulation task source that replaces the one still to fire and
  // keeps its old state.
  bool DispatchToggleEvents(bool opening, Element* source, bool as_modal);
  void DispatchPendingToggleEvent();
  // close fires at the next animation frame, before its callbacks, and only
  // for a document that has a window.
  void ScheduleCloseEvent();

  // The dialog is open in a connected tree, or no longer. While it is, it is
  // one of AllOpenDialogs() and has a close watcher, if its document has a
  // window.
  void DidOpenInDocument();
  void DidCloseInDocument();
  // What the dialog does as its close watcher fires.
  friend class DialogCloseWatcherEventListener;
  void CloseWatcherFiredCancel(Event& close_watcher_event);
  void CloseWatcherFiredClose();
  // Blink's SetCloseWatcherEnabledState(): enabled unless closedBy is none.
  void SetCloseWatcherEnabledState();

  std::u16string return_value_;
  std::optional<std::u16string> request_close_return_value_;
  // The invoker of the requestClose() that its close watcher runs, weak as in
  // Blink, so that a request that a listener canceled keeps nothing alive.
  cppgc::WeakMember<Element> request_close_source_element_;
  bool is_modal_ = false;
  // The element that had the focus when the dialog focusing steps ran, which
  // close() gives it back to, weak as in Blink.
  cppgc::WeakMember<Element> previously_focused_element_;
  // close() runs, so that removing the open attribute does nothing else.
  bool is_closing_ = false;
  cppgc::Member<ToggleEvent> pending_toggle_event_;
  // Which queued task fires the pending event: only the last one queued.
  uint64_t toggle_task_ = 0;
  cppgc::Member<CloseWatcher> close_watcher_;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_DIALOG_ELEMENT_H_
