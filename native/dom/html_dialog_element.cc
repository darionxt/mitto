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

#include "mitto/dom/html_dialog_element.h"

#include <optional>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_dialog_element.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/close_watcher.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/toggle_event.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class DialogCloseWatcherEventListener final : public NativeEventListener {
 public:
  explicit DialogCloseWatcherEventListener(HTMLDialogElement* dialog)
      : dialog_(dialog) {}

  void Invoke(ExecutionContext* target_context, Event* event) override {
    if (!dialog_) {
      return;
    }
    if (event->Type() == u"cancel") {
      dialog_->CloseWatcherFiredCancel(*event);
    } else if (event->Type() == u"close") {
      dialog_->CloseWatcherFiredClose();
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(dialog_);
    NativeEventListener::Trace(visitor);
  }

 private:
  const cppgc::WeakMember<HTMLDialogElement> dialog_;
};

// static
HTMLDialogElement* HTMLDialogElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLDialogElement>(document);
}

HTMLDialogElement::HTMLDialogElement(Document& document)
    : HTMLElement(document, u"dialog") {}

HTMLDialogElement::~HTMLDialogElement() = default;

const bindings::WrapperTypeInfo* HTMLDialogElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLDialogElement::kWrapperTypeInfo;
}

void HTMLDialogElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(pending_toggle_event_);
  visitor->Trace(request_close_source_element_);
  visitor->Trace(previously_focused_element_);
  visitor->Trace(close_watcher_);
}

// static
void HTMLDialogElement::HandleLightDismissForClick(
    const PointerEventFactory::PointerTarget& pointer_down_target,
    const PointerEventFactory::PointerTarget& pointer_up_target) {
  // If there aren't any open dialogs, there's nothing to light dismiss.
  Document& document = pointer_down_target.node->GetDocument();
  if (document.AllOpenDialogs().empty()) {
    return;
  }

  const HTMLDialogElement* const pointer_down_dialog =
      FindNearestDialog(pointer_down_target);
  if (pointer_down_dialog != FindNearestDialog(pointer_up_target)) {
    return;
  }
  HTMLDialogElement* const topmost_dialog = document.AllOpenDialogs().back();
  if (pointer_down_dialog == topmost_dialog) {
    return;
  }
  if (topmost_dialog->ClosedByStateOf() == ClosedByState::kAny) {
    topmost_dialog->RequestCloseInternal(/*return_value=*/std::nullopt,
                                         /*invoker=*/nullptr);
  }
}

// static
const HTMLDialogElement* HTMLDialogElement::FindNearestDialog(
    const PointerEventFactory::PointerTarget& target) {
  // First check if this is a click on a dialog's backdrop, which will show up
  // as a click on the dialog directly.
  if (target.node->IsElementNode() &&
      static_cast<const Element&>(*target.node).HasHTMLTagName(u"dialog")) {
    auto& dialog = static_cast<HTMLDialogElement&>(*target.node);
    if (dialog.IsOpenAndActive() && dialog.IsModal()) {
      const DOMRect* const rect = dialog.GetBoundingClientRectForBinding();
      // IsPointInside().
      if (target.client_x < rect->Left() || target.client_x >= rect->Right() ||
          target.client_y < rect->Top() || target.client_y >= rect->Bottom()) {
        return nullptr;  // Return nullptr for a backdrop click.
      }
    }
  }
  // Otherwise, walk up the tree looking for an open dialog.
  for (const Node* node = target.node.Get(); node;
       node = node->FlatTreeParent()) {
    if (node->IsElementNode() &&
        static_cast<const Element*>(node)->HasHTMLTagName(u"dialog")) {
      const auto* const dialog = static_cast<const HTMLDialogElement*>(node);
      if (dialog->IsOpenAndActive()) {
        return dialog;
      }
    }
  }
  return nullptr;
}

bool HTMLDialogElement::IsOpen() const {
  return FindAttribute(u"open");
}

bool HTMLDialogElement::IsOpenAndActive() const {
  return IsOpen() && IsConnected() && IsDocumentActive();
}

bool HTMLDialogElement::IsDocumentActive() const {
  const Window* const window = GetDocument().DefaultView();
  return window && window->HasContext();
}

HTMLDialogElement::ClosedByState HTMLDialogElement::ClosedByStateOf() const {
  if (const std::u16string* const value = FindAttribute(u"closedby")) {
    const std::u16string lower = base::ToLowerASCII(*value);
    if (lower == u"any") {
      return ClosedByState::kAny;
    }
    if (lower == u"none") {
      return ClosedByState::kNone;
    }
    if (lower == u"closerequest") {
      return ClosedByState::kCloseRequest;
    }
  }
  // The missing and invalid value default, Auto: closerequest for a modal
  // dialog, none for another.
  return is_modal_ ? ClosedByState::kCloseRequest : ClosedByState::kNone;
}

std::u16string HTMLDialogElement::ClosedBy() const {
  switch (ClosedByStateOf()) {
    case ClosedByState::kAny:
      return u"any";
    case ClosedByState::kCloseRequest:
      return u"closerequest";
    case ClosedByState::kNone:
      return u"none";
  }
  NOTREACHED();
}

void HTMLDialogElement::SetClosedBy(const std::u16string& value) {
  SetAttributeWithoutValidation(u"closedby", value);
}

void HTMLDialogElement::Show(bindings::ExceptionState& exception_state) {
  if (IsOpen()) {
    if (is_modal_) {
      exception_state.ThrowDOMException(
          "InvalidStateError",
          "The dialog is already open as a modal dialog, and therefore "
          "cannot be opened as a non-modal dialog.");
    }
    return;
  }
  if (!DispatchToggleEvents(/*opening=*/true, /*source=*/nullptr,
                            /*as_modal=*/false)) {
    return;
  }
  SetAttributeWithoutValidation(u"open", std::u16string());
  // Top layer elements like dialogs can be nested inside popovers: the
  // others close.
  HideAllPopoversUntil(
      TopLayerElementPopoverAncestor(*this), GetDocument(),
      HidePopoverFocusBehavior::kNone,
      HidePopoverTransitionBehavior::kFireEventsAndWaitForTransitions);
  SetFocusForDialogLegacy();
}

void HTMLDialogElement::ShowModal(bindings::ExceptionState& exception_state) {
  ShowModalInternal(/*invoker=*/nullptr, &exception_state);
}

void HTMLDialogElement::ShowModalInternal(
    Element* invoker,
    bindings::ExceptionState* exception_state) {
  const auto throw_error = [exception_state](const char* message) {
    if (exception_state) {
      exception_state->ThrowDOMException("InvalidStateError", message);
    }
  };
  if (IsOpen()) {
    if (!is_modal_) {
      throw_error(
          "The dialog is already open as a non-modal dialog, and therefore "
          "cannot be opened as a modal dialog.");
    }
    return;
  }
  if (!IsConnected()) {
    throw_error("The element is not in a Document.");
    return;
  }
  if (IsPopover() && PopoverOpen()) {
    throw_error(
        "The dialog is already open as a Popover, and therefore cannot be "
        "opened as a modal dialog.");
    return;
  }
  if (!IsDocumentActive()) {
    throw_error(
        "Invalid for dialogs within documents that are not fully active.");
    return;
  }
  if (!DispatchToggleEvents(/*opening=*/true, invoker, /*as_modal=*/true)) {
    return;
  }
  SetIsModal(true);
  // This makes the close watcher, now that the dialog is modal.
  SetAttributeWithoutValidation(u"open", std::u16string());
  SetCloseWatcherEnabledState();
  HideAllPopoversUntil(
      TopLayerElementPopoverAncestor(*this), GetDocument(),
      HidePopoverFocusBehavior::kNone,
      HidePopoverTransitionBehavior::kFireEventsAndWaitForTransitions);
  SetFocusForDialogLegacy();
}

void HTMLDialogElement::Close(
    const std::optional<std::u16string>& return_value) {
  CloseInternal(return_value, /*invoker=*/nullptr);
}

void HTMLDialogElement::CloseInternal(
    const std::optional<std::u16string>& return_value,
    Element* invoker) {
  if (is_closing_) {
    return;
  }
  bool was_modal = false;
  {
    const base::AutoReset<bool> closing(&is_closing_, true);
    if (!IsOpen()) {
      return;
    }
    DispatchToggleEvents(/*opening=*/false, invoker, /*as_modal=*/false);
    // A beforetoggle listener may have removed the open attribute itself.
    if (!IsOpen()) {
      return;
    }
    RemoveAttribute(QualifiedName{.local_name = u"open"});
    was_modal = is_modal_;
    SetIsModal(false);
    if (return_value) {
      return_value_ = *return_value;
    }
    ScheduleCloseEvent();
    DidCloseInDocument();
  }
  // The element that had the focus before the dialog focusing steps gets it
  // back, last, as its listeners may change the dialog: if the dialog was
  // modal, or the focus is in it in the flat tree.
  const cppgc::Persistent<Element> previously_focused_element(
      previously_focused_element_.Get());
  if (!previously_focused_element) {
    return;
  }
  previously_focused_element_ = nullptr;
  bool focus_is_inside = false;
  for (const Node* node = GetDocument().FocusedElement(); node;
       node = node->FlatTreeParent()) {
    if (node == this) {
      focus_is_inside = true;
      break;
    }
  }
  if (was_modal || focus_is_inside) {
    bindings::FocusOptions options;
    options.prevent_scroll = true;
    previously_focused_element->Focus(FocusParams(
        SelectionBehaviorOnFocus::kNone, FocusType::kScript, options));
  }
}

void HTMLDialogElement::RequestClose(
    const std::optional<std::u16string>& return_value,
    bindings::ExceptionState& exception_state) {
  RequestCloseInternal(return_value, /*invoker=*/nullptr);
}

void HTMLDialogElement::RequestCloseInternal(
    const std::optional<std::u16string>& return_value,
    Element* invoker) {
  if (!IsOpenAndActive() || !close_watcher_) {
    return;
  }
  close_watcher_->SetEnabled(true);
  request_close_return_value_ = return_value;
  request_close_source_element_ = invoker;
  close_watcher_->RequestClose(CloseWatcher::AllowCancel::kAlways);
  SetCloseWatcherEnabledState();
}

void HTMLDialogElement::CloseWatcherFiredCancel(Event& close_watcher_event) {
  // https://wicg.github.io/close-watcher/#patch-dialog cancelAction
  bindings::EventInit init;
  init.cancelable = close_watcher_event.Cancelable();
  Event* const dialog_event = Event::Create(u"cancel", init);
  dialog_event->SetTrusted(true);
  DispatchEvent(dialog_event);
  if (dialog_event->DefaultPrevented()) {
    close_watcher_event.PreventDefault();
  }
  dialog_event->SetDefaultHandled();
}

void HTMLDialogElement::CloseWatcherFiredClose() {
  // https://wicg.github.io/close-watcher/#patch-dialog closeAction
  const cppgc::Persistent<Element> source(request_close_source_element_);
  CloseInternal(request_close_return_value_, source);
  request_close_source_element_ = nullptr;
}

bool HTMLDialogElement::IsValidBuiltinCommand(HTMLElement& invoker,
                                              CommandEventType command) {
  return HTMLElement::IsValidBuiltinCommand(invoker, command) ||
         command == CommandEventType::kShowModal ||
         command == CommandEventType::kClose ||
         command == CommandEventType::kRequestClose;
}

bool HTMLDialogElement::HandleCommandInternal(HTMLElement& invoker,
                                              CommandEventType command) {
  if (!IsValidBuiltinCommand(invoker, command)) {
    return false;
  }
  if (HTMLElement::HandleCommandInternal(invoker, command)) {
    return true;
  }
  Window* const window = GetDocument().DefaultView();
  const auto add_console_message = [window](ConsoleLevel level,
                                            const char* message) {
    if (window) {
      window->AddConsoleMessage(level, message);
    }
  };

  // Dialog actions conflict with popovers. We should avoid trying do anything
  // with a dialog that is an open popover.
  if (IsPopover() && PopoverOpen()) {
    add_console_message(ConsoleLevel::kError,
                        "Dialog commands are ignored on open popovers.");
    return false;
  }

  const bool open = IsOpenAndActive();
  // A button's value attribute, which close() keeps as the return value only
  // if the button has one, as a null String leaves it in Blink.
  std::optional<std::u16string> return_value;
  if ((command == CommandEventType::kClose ||
       command == CommandEventType::kRequestClose) &&
      invoker.HasHTMLTagName(u"button")) {
    if (const std::u16string* const value = invoker.FindAttribute(u"value")) {
      return_value = *value;
    }
  }

  if (command == CommandEventType::kClose) {
    if (open) {
      CloseInternal(return_value, &invoker);
      return true;
    }
    add_console_message(
        ConsoleLevel::kWarning,
        "A command attempted to close an already closed Dialog");
  } else if (command == CommandEventType::kRequestClose) {
    if (open) {
      RequestCloseInternal(return_value, &invoker);
      return true;
    }
    add_console_message(
        ConsoleLevel::kWarning,
        "A command attempted to request to close an already closed Dialog");
  } else if (command == CommandEventType::kShowModal) {
    if (IsConnected() && !open) {
      // Blink's showModal() with ASSERT_NO_EXCEPTION, which drops what it
      // would throw in a release build.
      ShowModalInternal(&invoker, /*exception_state=*/nullptr);
      return true;
    }
    add_console_message(
        ConsoleLevel::kWarning,
        "A command attempted to open an already open Dialog as a modal");
  }
  return false;
}

Node::InsertionNotificationRequest HTMLDialogElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      HTMLElement::InsertedInto(insertion_point);
  // A dialog that moveBefore() moves keeps its close watcher.
  if (IsOpen() && insertion_point.IsConnected() &&
      !GetDocument().StatePreservingAtomicMoveInProgress()) {
    DidOpenInDocument();
  }
  return request;
}

void HTMLDialogElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  // A dialog that moveBefore() moves stays modal, with its close watcher.
  if (GetDocument().StatePreservingAtomicMoveInProgress() ||
      !insertion_point.IsConnected()) {
    return;
  }
  SetIsModal(false);
  GetDocument().RemoveFromTopLayer(*this);
  DidCloseInDocument();
}

void HTMLDialogElement::AttributeChanged(const QualifiedName& name,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"closedby") {
    const bool same = old_value && new_value ? *old_value == *new_value
                                             : old_value == new_value;
    if (!same) {
      SetCloseWatcherEnabledState();
    }
  } else if (name.local_name == u"open" && !is_closing_) {
    // Opening or closing it by the attribute alone fires no event, and a
    // modal one stays modal.
    if (!new_value) {
      DidCloseInDocument();
    } else if (!old_value && IsConnected()) {
      DidOpenInDocument();
    }
  }
}

bool HTMLDialogElement::DispatchToggleEvents(bool opening,
                                             Element* source,
                                             bool as_modal) {
  std::u16string old_state = opening ? u"closed" : u"open";
  const std::u16string new_state = opening ? u"open" : u"closed";
  ToggleEvent* const before_event = ToggleEvent::CreateTrusted(
      u"beforetoggle", old_state, new_state, /*cancelable=*/opening, source);
  // ShadowRootReferenceTarget makes a source's events composed.
  const bool composed = source && ShadowRootReferenceTargetEnabled();
  before_event->SetComposed(composed);
  if (!DispatchEvent(before_event)) {
    return false;
  }
  if (opening && (IsOpen() || (as_modal && (!IsConnected() ||
                                            (IsPopover() && PopoverOpen()))))) {
    return false;
  }
  if (pending_toggle_event_) {
    old_state = pending_toggle_event_->OldState();
  }
  pending_toggle_event_ = ToggleEvent::CreateTrusted(
      u"toggle", old_state, new_state, /*cancelable=*/false, source);
  pending_toggle_event_->SetComposed(composed);
  const uint64_t task = ++toggle_task_;
  WindowTasks* const tasks = GetDocument().GetTasks();
  if (!tasks) {
    return true;
  }
  tasks->PostTask(TaskType::kDOMManipulation,
                  base::BindOnce(
                      [](const cppgc::Persistent<HTMLDialogElement>& dialog,
                         uint64_t task) {
                        if (dialog->toggle_task_ == task) {
                          dialog->DispatchPendingToggleEvent();
                        }
                      },
                      cppgc::Persistent<HTMLDialogElement>(this), task));
  return true;
}

// The pending event goes only once the dispatch is done, as in Blink, so a
// show() or close() in a toggle listener queues no toggle event of its own.
void HTMLDialogElement::DispatchPendingToggleEvent() {
  if (!pending_toggle_event_) {
    return;
  }
  DispatchEvent(pending_toggle_event_.Get());
  pending_toggle_event_ = nullptr;
}

void HTMLDialogElement::ScheduleCloseEvent() {
  Window* const window = GetDocument().DefaultView();
  if (!window) {
    return;
  }
  Event* const event = Event::Create(u"close", bindings::EventInit());
  event->SetTrusted(true);
  window->EnqueueAnimationFrameEvent(*this, *event);
}

void HTMLDialogElement::DidOpenInDocument() {
  GetDocument().AllOpenDialogs().push_back(this);
  Window* const window = GetDocument().DefaultView();
  if (!window) {
    return;
  }
  close_watcher_ = CloseWatcher::Create(*window);
  if (!close_watcher_) {
    return;
  }
  SetCloseWatcherEnabledState();
  auto* const listener =
      bindings::MakeGarbageCollected<DialogCloseWatcherEventListener>(this);
  for (const char16_t* const type : {u"close", u"cancel"}) {
    close_watcher_->AddNativeEventListener(type, listener, /*capture=*/false,
                                           /*passive=*/std::nullopt,
                                           /*signal=*/nullptr);
  }
}

void HTMLDialogElement::DidCloseInDocument() {
  GetDocument().AllOpenDialogs().EraseIf(
      [this](const HTMLDialogElement* dialog) { return dialog == this; });
  if (close_watcher_) {
    close_watcher_->Destroy();
    close_watcher_ = nullptr;
  }
}

void HTMLDialogElement::SetCloseWatcherEnabledState() {
  if (!IsOpenAndActive() || !close_watcher_) {
    return;
  }
  close_watcher_->SetEnabled(ClosedByStateOf() != ClosedByState::kNone);
}

void HTMLDialogElement::SetIsModal(bool is_modal) {
  if (is_modal == is_modal_) {
    return;
  }
  Document& document = GetDocument();
  // Before the change, as one that is no longer modal is never the active one.
  const HTMLDialogElement* const old_modal_dialog =
      document.ActiveModalDialog();
  document.ChangeIsInTopLayer(*this, [&] {
    is_modal_ = is_modal;
    if (is_modal) {
      document.AddToTopLayer(*this);
    } else {
      document.ScheduleForTopLayerRemoval(*this, TopLayerReason::kDialog);
    }
  });
  // InertSubtreesChanged(): what is inert is restyled, also as the dialog
  // leaves the document, where its own pseudo-classes change no style. The
  // change of :modal that follows wakes what waits for one.
  if (document.ActiveModalDialog() != old_modal_dialog) {
    style_invalidation::DidChangeDocument(document);
  }
  PseudoStateChanged(CssPseudoType::kModal);
}

void HTMLDialogElement::SetFocusForDialogLegacy() {
  if (!IsConnected()) {
    return;
  }
  Document& document = GetDocument();
  previously_focused_element_ = document.FocusedElement();
  Element* control = nullptr;
  Node* next = nullptr;
  for (Node* node = FlatTreeNext(*this, this); node; node = next) {
    next = node->IsElementNode() &&
                   static_cast<Element*>(node)->HasHTMLTagName(u"dialog")
               ? FlatTreeNextSkippingChildren(*node, this)
               : FlatTreeNext(*node, this);
    if (!node->IsElementNode()) {
      continue;
    }
    auto* const element = static_cast<Element*>(node);
    if (element->IsAutofocusable() && element->IsFocusable()) {
      control = element;
      break;
    }
    if (!control && element->IsFocusable()) {
      control = element;
    }
  }
  if (!control) {
    control = this;
  }
  // Its listeners may move the control out of the document.
  const cppgc::Persistent<Element> held(control);
  if (control->IsFocusable()) {
    control->Focus();
  } else {
    document.ClearFocusedElement();
  }
  control->GetDocument().FinalizeAutofocusAfterFocusingSteps();
}

void HTMLDialogElement::SetFocusForDialog() {
  previously_focused_element_ = GetDocument().FocusedElement();
  Element* control = GetFocusDelegate();
  if (IsAutofocusable() || !control) {
    control = this;
  }
  const cppgc::Persistent<Element> held(control);
  if (control->IsFocusable()) {
    control->Focus();
  } else if (is_modal_) {
    control->GetDocument().ClearFocusedElement();
  }
  control->GetDocument().FinalizeAutofocusAfterFocusingSteps();
}

Element::FocusableState HTMLDialogElement::SupportsFocus() const {
  return FocusableState::kFocusable;
}

bool HTMLDialogElement::IsKeyboardFocusable() const {
  if (!IsFocusable()) {
    return false;
  }
  // As <dialog tabindex=0> and <dialog contenteditable> are.
  return Element::SupportsFocus() != FocusableState::kNotFocusable &&
         ReflectedIntegerAttribute(u"tabindex") >= 0;
}

}  // namespace mitto
