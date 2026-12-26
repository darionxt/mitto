// Copyright (C) 2005, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/radio_input_type.cc

#include "mitto/dom/radio_input_type.h"

#include <string_view>

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/style/computed_style.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {
namespace {

std::u16string_view NameOf(const HTMLInputElement& input) {
  const std::u16string* const name = input.FindAttribute(u"name");
  return name ? std::u16string_view(*name) : std::u16string_view();
}

HTMLInputElement* NextInputElement(const HTMLInputElement& element,
                                   const HTMLFormElement* form,
                                   bool forward) {
  const Node* const stay_within = form ? &form->ListedElementsScope() : nullptr;
  const Node* node = &element;
  while (Node* const next = forward
                                ? NodeTraversal::Next(*node, stay_within)
                                : NodeTraversal::Previous(*node, stay_within)) {
    if (next->IsElementNode() &&
        static_cast<Element*>(next)->HasHTMLTagName(u"input")) {
      return static_cast<HTMLInputElement*>(next);
    }
    node = next;
  }
  return nullptr;
}

// This goes by the tree, so that radio buttons without a name are one group
// here, by the form owner.
HTMLInputElement* NextRadioButtonInGroup(const HTMLInputElement& current,
                                         bool forward) {
  const HTMLFormElement* const form = current.Form();
  for (HTMLInputElement* input = NextInputElement(current, form, forward);
       input; input = NextInputElement(*input, form, forward)) {
    if (input->IsRadioButton() && input->Form() == form &&
        NameOf(*input) == NameOf(current)) {
      return input;
    }
  }
  return nullptr;
}

HTMLInputElement* FindNextFocusableRadioButtonInGroup(
    const HTMLInputElement& current,
    bool forward) {
  for (HTMLInputElement* input = NextRadioButtonInGroup(current, forward);
       input; input = NextRadioButtonInGroup(*input, forward)) {
    if (input->IsFocusable()) {
      return input;
    }
  }
  return nullptr;
}

}  // namespace

RadioInputType::RadioInputType(HTMLInputElement& element)
    : BaseCheckableInputType(Type::kRadio, element) {}

bool RadioInputType::ValueMissing(std::u16string_view) const {
  HTMLInputElement& input = GetElement();
  const std::u16string* const name = input.FindAttribute(u"name");
  if (!name || name->empty()) {
    return false;
  }
  // RadioButtonGroupScope::IsInRequiredGroup() and
  // CheckedRadioButtonForGroup() of the form whose group it joined, or of its
  // tree, or for a radio button of no form that is not connected, the walk of
  // its tree from its root.
  if (const HTMLFormElement* const form = input.RadioButtonGroupForm()) {
    const HTMLFormElement::RadioGroupState state =
        form->GetRadioGroupState(*name);
    return state.has_required && !state.has_checked;
  }
  bool is_member = false;
  bool is_required = false;
  bool is_checked = false;
  for (const HTMLInputElement* const another : input.RadioButtonGroup()) {
    if (another == &input) {
      is_member = true;
    }
    if (another->Checked()) {
      is_checked = true;
    }
    if (another->FindAttribute(u"required")) {
      is_required = true;
    }
  }
  return is_member && is_required && !is_checked;
}

void RadioInputType::HandleKeydownEvent(KeyboardEvent& event) {
  HTMLInputElement& input = GetElement();
  if (!input.GetLayoutObject()) {
    return;
  }
  BaseCheckableInputType::HandleKeydownEvent(event);
  if (event.DefaultHandled()) {
    return;
  }
  const std::u16string& key = event.Key();
  const bool is_vertical = key == u"ArrowUp" || key == u"ArrowDown";
  if (!is_vertical && key != u"ArrowLeft" && key != u"ArrowRight") {
    return;
  }
  if (event.CtrlKey() || event.MetaKey() || event.AltKey()) {
    return;
  }

  // Left and up mean "previous radio button". Right and down mean "next radio
  // button", but in text from right to left, where left means the next.
  // HTMLElement::ComputedTextDirection().
  const ComputedStyle* const style = input.GetComputedStyle();
  const bool is_rtl = style && style->Direction() == TextDirection::kRtl;
  const bool forward =
      key == u"ArrowDown" || key == (is_rtl ? u"ArrowLeft" : u"ArrowRight");

  // Force layout for IsFocusable() in FindNextFocusableRadioButtonInGroup().
  Document& document = input.GetDocument();
  document.UpdateStyleAndLayout();
  HTMLInputElement* next = FindNextFocusableRadioButtonInGroup(input, forward);
  if (!next) {
    // Traverse in reverse direction till last or first radio button.
    HTMLInputElement* further =
        FindNextFocusableRadioButtonInGroup(input, !forward);
    while (further) {
      next = further;
      further = FindNextFocusableRadioButtonInGroup(*further, !forward);
    }
  }
  if (!next) {
    return;
  }
  const cppgc::Persistent<HTMLInputElement> next_input(next);
  document.SetFocusedElement(
      next, FocusParams(SelectionBehaviorOnFocus::kRestore, FocusType::kNone));
  next_input->DispatchSimulatedClick(event);
  event.SetDefaultHandled();
}

void RadioInputType::HandleKeyupEvent(KeyboardEvent& event) {
  if (event.Key() != u" ") {
    return;
  }
  // If an unselected radio is tabbed into (because the entire group has nothing
  // checked, or because of some explicit .focus() call), then allow space to
  // check it.
  if (GetElement().Checked()) {
    // If we are going to skip DispatchSimulatedClickIfActive(), then at least
    // call SetActive(false) to prevent the radio from being stuck in the active
    // state.
    GetElement().SetActive(false);
  } else {
    DispatchSimulatedClickIfActive(event);
  }
}

std::u16string RadioInputType::ValueMissingText() const {
  return Locale::DefaultLocale().QueryString(
      Locale::StringId::kValueMissingRadio);
}

}  // namespace mitto
