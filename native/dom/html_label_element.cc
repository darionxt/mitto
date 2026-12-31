// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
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
// Upstream: third_party/blink/renderer/core/html/forms/html_label_element.cc

#include "mitto/dom/html_label_element.h"

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_label_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/event_target.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/mouse_event.h"
#include "mitto/dom/selection_controller.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Whether a click on `label` comes while its document has a selection that the
// mouse was not pressed on, as after a drag across the label's text. Not for a
// click of no place, as click() fires, for a label that can't be selected, or
// for a click on something that starts no selection, such as an image.
bool IsLabelTextSelected(const HTMLLabelElement& label,
                         const Event& click,
                         const Node* target) {
  if (!click.IsMouseEvent() ||
      !static_cast<const MouseEvent&>(click).HasPosition()) {
    return false;
  }
  const Document& document = label.GetDocument();
  const FrameSelection* const selection = document.ExistingFrameSelection();
  const LayoutObject* const layout_object = label.GetLayoutObject();
  if (!selection || !selection->IsAvailable() || !layout_object ||
      !layout_object->Style().IsSelectable() ||
      !selection->ComputeVisibleSelectionInDomTree().IsRange()) {
    return false;
  }
  const EventHandler* const event_handler = document.ExistingEventHandler();
  if (event_handler && event_handler->GetSelectionController()
                           .MouseDownWasSingleClickInSelection()) {
    return false;
  }
  return target && CanStartSelection(*target);
}

}  // namespace

// static
HTMLLabelElement* HTMLLabelElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLLabelElement>(document);
}

HTMLLabelElement::HTMLLabelElement(Document& document)
    : HTMLElement(document, u"label") {}

const bindings::WrapperTypeInfo* HTMLLabelElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLLabelElement::kWrapperTypeInfo;
}

void HTMLLabelElement::AccessKeyAction() {
  if (HTMLElement* const element = Control()) {
    element->AccessKeyAction();
  } else {
    HTMLElement::AccessKeyAction();
  }
}

// https://html.spec.whatwg.org/C/#labeled-control
HTMLElement* HTMLLabelElement::ControlForBinding() const {
  const std::u16string* const control_id = FindAttribute(u"for");
  if (!control_id) {
    // Without a for attribute, the first labelable HTML descendant.
    for (Node* node = FirstChild(); node; node = node->NextInTree(this)) {
      if (node->IsElementNode() &&
          static_cast<Element*>(node)->IsHTMLElement() &&
          static_cast<HTMLElement*>(node)->IsLabelable()) {
        return static_cast<HTMLElement*>(node);
      }
    }
    return nullptr;
  }
  // IsInTreeScope(): connected, or in a shadow tree.
  Element* element = nullptr;
  if (const ShadowRoot* const shadow_root = ContainingShadowRoot()) {
    element = shadow_root->GetElementById(*control_id);
  } else if (IsConnected()) {
    element = GetDocument().GetElementById(*control_id);
  }
  if (element && element->IsHTMLElement() &&
      static_cast<HTMLElement*>(element)->IsLabelable()) {
    return static_cast<HTMLElement*>(element);
  }
  return nullptr;
}

HTMLElement* HTMLLabelElement::Control() const {
  HTMLElement* const control = ControlForBinding();
  if (!control) {
    return nullptr;
  }
  if (Element* const target = control->GetShadowReferenceTarget()) {
    return target->IsHTMLElement() ? static_cast<HTMLElement*>(target)
                                   : nullptr;
  }
  return control;
}

void HTMLLabelElement::SetActive(bool active) {
  // Update our status first.
  HTMLElement::SetActive(active);

  // Also update our corresponding control.
  HTMLElement* const control_element = Control();
  if (control_element && control_element->IsActive() != IsActive()) {
    control_element->SetActive(IsActive());
  }
}

void HTMLLabelElement::SetHovered(bool hovered) {
  // Update our status first.
  HTMLElement::SetHovered(hovered);

  // Also update our corresponding control.
  HTMLElement* const element = Control();
  if (element && element->IsHovered() != IsHovered()) {
    element->SetHovered(IsHovered());
  }
}

HTMLElement* HTMLLabelElement::FormForBinding() const {
  HTMLElement* const control = Control();
  if (!control) {
    return nullptr;
  }
  // A form control's, and a form-associated custom element's, which its
  // ElementInternals has.
  if (control->IsFormControlElement() ||
      control->IsFormAssociatedCustomElement()) {
    return control->ToListedElementOrNull()->RetargetedForm();
  }
  return nullptr;
}

bool HTMLLabelElement::IsInteractiveContent() const {
  return true;
}

void HTMLLabelElement::Focus(const FocusParams& params) {
  GetDocument().UpdateStyleAndLayoutTreeForElement(*this);
  if (IsFocusable()) {
    HTMLElement::Focus(params);
    return;
  }
  if (params.type == FocusType::kAccessKey) {
    return;
  }
  // To match other browsers, Blink restores the control's selection always.
  if (HTMLElement* const element = Control()) {
    element->Focus(FocusParams(SelectionBehaviorOnFocus::kRestore, params.type,
                               params.options, params.focus_trigger,
                               params.initiator_frame));
  }
}

bool HTMLLabelElement::IsInInteractiveContent(const Event& event) const {
  const EventPath& path = *event.GetEventPath();
  for (size_t i = 0; i < path.size(); ++i) {
    const Node& node = path.at(i).GetNode();
    if (&node == this) {
      return false;
    }
    if (node.IsElementNode() &&
        static_cast<const Element&>(node).IsHTMLElement() &&
        static_cast<const HTMLElement&>(node).IsInteractiveContent()) {
      return true;
    }
  }
  // Blink's NOTREACHED(): a label's default handler runs for a path it is on.
  return false;
}

bool HTMLLabelElement::IsInInteractiveContent(const Node* node) const {
  if (!node || !IsShadowIncludingInclusiveAncestorOf(*node)) {
    return false;
  }
  while (node && node != this) {
    if (node->IsElementNode() &&
        static_cast<const Element*>(node)->IsHTMLElement() &&
        static_cast<const HTMLElement*>(node)->IsInteractiveContent()) {
      return true;
    }
    node = node->ParentOrShadowHostNode();
  }
  return false;
}

void HTMLLabelElement::DefaultEventHandler(Event& event) {
  DefaultEventHandlerInternal(event);
  HTMLElement::DefaultEventHandler(event);
}

void HTMLLabelElement::DefaultEventHandlerInternal(Event& event) {
  if (event.Type() != u"click" || processing_click_) {
    return;
  }
  const cppgc::Persistent<HTMLElement> element(Control());
  // If we can't find a control or if the control received the click event,
  // then there's no need for us to do anything.
  if (!element) {
    return;
  }
  // RawTarget(): the click's own target, which the event has again once its
  // listeners have run.
  EventTarget* const raw_target = event.Target();
  Node* const target_node = raw_target ? raw_target->ToNode() : nullptr;
  if (target_node) {
    if (element->IsShadowIncludingInclusiveAncestorOf(*target_node)) {
      return;
    }
    const bool check_before_handler =
        bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
            ->features()
            .IsEnabled(bindings::RuntimeFeature::
                           kLabelInteractiveContentCheckBeforeHandler);
    if (check_before_handler ? IsInInteractiveContent(event)
                             : IsInInteractiveContent(target_node)) {
      return;
    }
  }
  const cppgc::Persistent<HTMLLabelElement> self(this);
  GetDocument().UpdateStyleAndLayout();
  const bool is_label_text_selected =
      IsLabelTextSelected(*this, event, target_node);
  // A drag across the label's text only selects it: the control gets neither
  // the click nor the focus.
  if (is_label_text_selected &&
      static_cast<const MouseEvent&>(event).Detail() == 1) {
    return;
  }
  processing_click_ = true;
  // The control takes the focus first, as a script's move unless a person
  // clicked, and keeps its selection. A double or a triple click, which selects
  // the label's text, only clicks it.
  if (!is_label_text_selected && (element->IsMouseFocusable() ||
                                  element->IsShadowHostWithDelegatesFocus())) {
    element->Focus(FocusParams(
        SelectionBehaviorOnFocus::kRestore,
        event.IsTrusted() ? FocusType::kMouse : FocusType::kScript));
  }
  // Click the corresponding control.
  element->DispatchSimulatedClick(event);
  processing_click_ = false;
  event.SetDefaultHandled();
}

bool HTMLLabelElement::HasActivationBehavior() const {
  if (!CleanUpActivationBehaviorEnabled()) {
    return true;
  }
  return Control();
}

}  // namespace mitto
