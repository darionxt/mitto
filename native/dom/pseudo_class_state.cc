// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
//           (C) 2000 Simon Hausmann <hausmann@kde.org>
// Copyright (C) 2003, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
//           (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2011 Motorola Mobility, Inc.  All rights reserved.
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

#include "mitto/dom/pseudo_class_state.h"

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <string_view>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/strings/string_util.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_internals.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_opt_group_element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/html_text_area_element.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text_control_element.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "v8/include/cppgc/macros.h"

namespace mitto::pseudo_class_state {

namespace {

bool HasAttribute(const Element& element, std::u16string_view name) {
  return element.FindAttribute(name) != nullptr;
}

bool IsHTML(const Node* node, std::u16string_view name) {
  return node && node->IsElementNode() &&
         static_cast<const Element*>(node)->HasHTMLTagName(name);
}

bool IsInNamespace(const Element& element,
                   std::u16string_view local_name,
                   std::u16string_view namespace_uri) {
  return element.LocalName() == local_name &&
         element.NamespaceURI() == namespace_uri;
}

bool IsOneOf(std::u16string_view value,
             std::initializer_list<std::u16string_view> values) {
  return std::find(values.begin(), values.end(), value) != values.end();
}

// D1: the type of an input, as Blink's InputType::NormalizeTypeName() gives
// it.
std::u16string InputType(const Element& input) {
  const std::u16string* type = input.FindAttribute(u"type");
  if (!type) {
    return u"text";
  }
  const std::u16string lower = base::ToLowerASCII(*type);
  if (IsOneOf(lower,
              {u"button", u"checkbox", u"color",  u"date",  u"datetime-local",
               u"email",  u"file",     u"hidden", u"image", u"month",
               u"number", u"password", u"radio",  u"range", u"reset",
               u"search", u"submit",   u"tel",    u"text",  u"time",
               u"url",    u"week"})) {
    return lower;
  }
  return u"text";
}

bool IsTextFieldType(std::u16string_view type) {
  return IsOneOf(type, {u"text", u"search", u"tel", u"url", u"email",
                        u"password", u"number"});
}

bool IsTemporalType(std::u16string_view type) {
  return IsOneOf(type,
                 {u"date", u"datetime-local", u"month", u"time", u"week"});
}

// An input element, which keeps its checkedness, its indeterminate flag and
// its value, as Blink's does.
const HTMLInputElement& AsInput(const Element& input) {
  return static_cast<const HTMLInputElement&>(input);
}

// D2: the value of an input, null where the value attribute is for a type
// whose value is the attribute itself and it has none.
std::optional<std::u16string> InputValue(const Element& input,
                                         std::u16string_view type) {
  if (IsOneOf(type, {u"hidden", u"submit", u"reset", u"button", u"image"})) {
    const std::u16string* attribute = input.FindAttribute(u"value");
    return attribute ? std::optional<std::u16string>(*attribute) : std::nullopt;
  }
  return AsInput(input).Value();
}

// A textarea's value (html_text_area_element.h), which follows its text until
// a script sets it.
std::u16string TextAreaValue(const Element& textarea) {
  return static_cast<const HTMLTextAreaElement&>(textarea).Value();
}

// D3: the form owner of a listed element (listed_element.h).
const Element* FormOwner(const Element& control) {
  ListedElement* const listed =
      ListedElement::From(const_cast<Element&>(control));
  return listed ? listed->Form() : nullptr;
}

bool IsFormControl(const Element& element) {
  return element.HasHTMLTagName(u"button") ||
         element.HasHTMLTagName(u"input") ||
         element.HasHTMLTagName(u"select") ||
         element.HasHTMLTagName(u"textarea");
}

// The first legend element child of a fieldset.
const Element* LegendOf(const Element& fieldset) {
  for (const Node* child = fieldset.FirstChild(); child;
       child = child->NextSibling()) {
    if (IsHTML(child, u"legend")) {
      return static_cast<const Element*>(child);
    }
  }
  return nullptr;
}

// D4: whether a disabled fieldset ancestor disables `element`, but in that
// fieldset's first legend.
bool HasDisabledFieldSetAncestor(const Element& element) {
  const Element* last_legend = nullptr;
  for (const Element* ancestor = element.ParentElement(); ancestor;
       ancestor = ancestor->ParentElement()) {
    if (!ancestor->IsHTMLElement()) {
      continue;
    }
    if (ancestor->HasHTMLTagName(u"legend")) {
      last_legend = ancestor;
    }
    if (ancestor->HasHTMLTagName(u"fieldset") &&
        HasAttribute(*ancestor, u"disabled")) {
      // Blink's UpdateAncestorDisabledState(): only the fieldset's first
      // legend, if it has one, keeps what is inside it enabled.
      if (last_legend && last_legend == LegendOf(*ancestor)) {
        continue;
      }
      return true;
    }
  }
  return false;
}

bool IsActuallyDisabled(const Element& element) {
  return HasAttribute(element, u"disabled") ||
         HasDisabledFieldSetAncestor(element);
}

// D6: a radio's group, the radios of its name in its form owner's group or,
// with no form, its tree's, as HTMLInputElement::RadioButtonGroup() gives
// them to checkedness, and the one of them that is checked.
struct RadioGroup {
  CPPGC_PLUGIN_IGNORE("The radio's tree holds them.")
  std::vector<const Element*> members;
  CPPGC_PLUGIN_IGNORE("The radio's tree holds it.")
  raw_ptr<const Element> checked = nullptr;
};

std::optional<RadioGroup> RadioGroupOf(const Element& radio) {
  const std::u16string* name = radio.FindAttribute(u"name");
  if (!name || name->empty()) {
    return std::nullopt;
  }
  RadioGroup group;
  for (const HTMLInputElement* const input :
       const_cast<HTMLInputElement&>(AsInput(radio)).RadioButtonGroup()) {
    group.members.push_back(input);
    if (input->Checked()) {
      group.checked = input;
    }
  }
  return group;
}

// Blink's HTMLInputElement::ShouldAppearChecked().
bool IsInputChecked(const Element& input, std::u16string_view type) {
  return (type == u"checkbox" || type == u"radio") && AsInput(input).Checked();
}

// The button type state Submit of a button element.
bool IsSubmitButton(const Element& button) {
  if (const std::u16string* type = button.FindAttribute(u"type")) {
    if (base::EqualsCaseInsensitiveASCII(*type, u"submit")) {
      return true;
    }
    if (base::EqualsCaseInsensitiveASCII(*type, u"reset") ||
        base::EqualsCaseInsensitiveASCII(*type, u"button")) {
      return false;
    }
  }
  return !HasAttribute(button, u"command") &&
         !HasAttribute(button, u"commandfor");
}

bool CanBeSuccessfulSubmitButton(const Element& element) {
  if (element.HasHTMLTagName(u"input")) {
    return IsOneOf(InputType(element), {u"submit", u"image"});
  }
  if (!element.HasHTMLTagName(u"button") || !IsSubmitButton(element)) {
    return false;
  }
  // A select's slotted button: its first element child in menu-list mode.
  const Element* const parent = element.ParentElement();
  return !(parent && parent->HasHTMLTagName(u"select") &&
           parent->FirstElementChild() == &element &&
           static_cast<const HTMLSelectElement*>(parent)->UsesMenuList());
}

// Whether `element` is its form's default button: the first control, in
// tree order, that the form owns and that can submit, disabled or not.
bool IsDefaultButton(const Element& element) {
  const Element* const form = FormOwner(element);
  if (!form) {
    return false;
  }
  // The form's listed elements, in tree order, those of the shadow trees
  // whose host's reference target it is too.
  for (ListedElement* const listed :
       static_cast<const HTMLFormElement*>(form)->ListedElements().ToVector()) {
    const HTMLElement& candidate = listed->ToHTMLElement();
    if (CanBeSuccessfulSubmitButton(candidate)) {
      return &candidate == &element;
    }
  }
  return false;
}

bool SupportsRequired(std::u16string_view type) {
  return IsTextFieldType(type) || IsTemporalType(type) ||
         IsOneOf(type, {u"checkbox", u"radio", u"file"});
}

// D8: whether a node is editable or an editing host. In design mode, every
// connected HTML element is, whatever its contenteditable says.
bool IsEditableOrEditingHost(const Node& node) {
  if (node.IsElementNode()) {
    const auto& element = static_cast<const Element&>(node);
    if (element.IsHTMLElement()) {
      const std::u16string* const value =
          element.FindAttribute(u"contenteditable");
      const std::u16string lower =
          value ? base::ToLowerASCII(*value) : std::u16string(u"inherit");
      if (lower.empty() || lower == u"true" || lower == u"plaintext-only") {
        return true;
      }
      if (element.GetDocument().InDesignMode() && element.IsConnected()) {
        return true;
      }
      if (lower == u"false") {
        return false;
      }
    }
  }
  const Node* const parent = node.ParentNode();
  if (!parent || !IsEditableOrEditingHost(*parent)) {
    return false;
  }
  if (!node.IsElementNode()) {
    return parent->IsElementNode() &&
           static_cast<const Element*>(parent)->IsHTMLElement();
  }
  const auto& element = static_cast<const Element&>(node);
  return element.IsHTMLElement() ||
         IsInNamespace(element, u"svg", html_names::kSvgNamespace) ||
         IsInNamespace(element, u"math", html_names::kMathMlNamespace);
}

// The direction of the first strong character of `text`, if it has one.
std::optional<bool> FirstStrongIsRightToLeft(std::u16string_view text) {
  for (size_t i = 0; i < text.size();) {
    const char16_t lead = text[i++];
    UChar32 c = lead;
    if (U16_IS_LEAD(lead) && i < text.size() && U16_IS_TRAIL(text[i])) {
      c = U16_GET_SUPPLEMENTARY(lead, text[i]);
      ++i;
    }
    switch (u_charDirection(c)) {
      case U_LEFT_TO_RIGHT:
        return false;
      case U_RIGHT_TO_LEFT:
      case U_RIGHT_TO_LEFT_ARABIC:
        return true;
      default:
        break;
    }
  }
  return std::nullopt;
}

bool HasValidDir(const Element& element) {
  const std::u16string* dir = element.FindAttribute(u"dir");
  return dir && (base::EqualsCaseInsensitiveASCII(*dir, u"ltr") ||
                 base::EqualsCaseInsensitiveASCII(*dir, u"rtl") ||
                 base::EqualsCaseInsensitiveASCII(*dir, u"auto"));
}

// Whether the auto directionality of an ancestor reads inside `element`,
// which it does not for bdi, script, style and textarea, nor for an HTML
// element with a valid dir.
bool IsInAutoDirectionTraversal(const Element& element) {
  return !(
      element.HasHTMLTagName(u"bdi") || element.HasHTMLTagName(u"script") ||
      element.HasHTMLTagName(u"style") || element.HasHTMLTagName(u"textarea") ||
      (element.IsHTMLElement() && HasValidDir(element)));
}

// The HTML Standard's contained text auto directionality, as Blink's
// ResolveAutoDirectionality() reads it: the first strong character of the
// text inside `root`, but that a slot of a shadow tree gives its host's
// directionality.
std::optional<bool> ContainedTextIsRightToLeft(const Element& root) {
  for (const Node* node = root.FirstChild(); node;) {
    if (node->IsElementNode()) {
      const auto& child = static_cast<const Element&>(*node);
      if (!IsInAutoDirectionTraversal(child)) {
        node = node->NextInTreeSkippingChildren(&root);
        continue;
      }
      if (child.HasHTMLTagName(u"slot")) {
        if (ShadowRoot* const shadow_root = child.ContainingShadowRoot()) {
          return IsRightToLeft(*shadow_root->Host());
        }
      }
    } else if (node->IsTextNode() ||
               node->GetNodeType() == Node::kCdataSectionNode) {
      if (const std::optional<bool> rtl = FirstStrongIsRightToLeft(
              static_cast<const CharacterData*>(node)->Data())) {
        return *rtl;
      }
    }
    node = node->NextInTree(&root);
  }
  return std::nullopt;
}

// An element's auto directionality.
bool AutoDirectionIsRightToLeft(const Element& element) {
  if (element.HasHTMLTagName(u"textarea")) {
    return FirstStrongIsRightToLeft(TextAreaValue(element)).value_or(false);
  }
  if (element.HasHTMLTagName(u"input")) {
    const std::u16string type = InputType(element);
    if (IsOneOf(type,
                {u"text", u"search", u"tel", u"url", u"email", u"password",
                 u"submit", u"reset", u"button", u"hidden"})) {
      return FirstStrongIsRightToLeft(InputValue(element, type).value_or(u""))
          .value_or(false);
    }
  }
  // A slot of a shadow tree reads what it takes, if it takes anything, as
  // Blink's ResolveAutoDirectionality() does.
  if (element.HasHTMLTagName(u"slot")) {
    const auto& slot = static_cast<const HTMLSlotElement&>(element);
    if (slot.SupportsAssignment()) {
      CPPGC_PLUGIN_IGNORE("The slot's host holds them.")
      const std::vector<Node*> assigned = slot.AssignedNodes();
      if (!assigned.empty()) {
        for (const Node* const node : assigned) {
          if (node->IsTextNode()) {
            if (const std::optional<bool> rtl = FirstStrongIsRightToLeft(
                    static_cast<const CharacterData*>(node)->Data())) {
              return *rtl;
            }
          } else if (node->IsElementNode() &&
                     IsInAutoDirectionTraversal(
                         static_cast<const Element&>(*node))) {
            if (const std::optional<bool> rtl = ContainedTextIsRightToLeft(
                    static_cast<const Element&>(*node))) {
              return *rtl;
            }
          }
        }
        return false;
      }
    }
  }
  return ContainedTextIsRightToLeft(element).value_or(false);
}

// The language that the response's Content-Language or a content-language
// meta gave the document, or null.
const std::optional<std::u16string>& DocumentContentLanguage(
    const Document& document) {
  return document.ContentLanguage();
}

}  // namespace

bool IsLink(const Element& element) {
  if (element.HasHTMLTagName(u"a") || element.HasHTMLTagName(u"area")) {
    return HasAttribute(element, u"href");
  }
  if (element.HasHTMLTagName(u"img")) {
    return HasAttribute(element, u"usemap");
  }
  if (IsInNamespace(element, u"a", html_names::kSvgNamespace)) {
    return HasAttribute(element, u"href") ||
           element.FindAttribute(QualifiedName{
               .local_name = u"href",
               .namespace_uri = std::u16string(html_names::kXlinkNamespace)});
  }
  return false;
}

// A form-associated custom element, whose ElementInternals answers for it
// (html_element.h), or null: a form control, customized, answers itself, as
// an output does by matching neither :enabled nor :disabled.
const HTMLElement* AsFormAssociatedCustomElement(const Element& element) {
  if (!element.IsHTMLElement()) {
    return nullptr;
  }
  const auto& html_element = static_cast<const HTMLElement&>(element);
  return !html_element.IsFormControlElement() &&
                 html_element.IsFormAssociatedCustomElement()
             ? &html_element
             : nullptr;
}

bool MatchesEnabled(const Element& element) {
  if (element.HasHTMLTagName(u"option")) {
    return static_cast<const HTMLOptionElement&>(element)
        .MatchesEnabledPseudoClass();
  }
  if (element.HasHTMLTagName(u"optgroup")) {
    return static_cast<const HTMLOptGroupElement&>(element)
        .MatchesEnabledPseudoClass();
  }
  if (IsFormControl(element) || element.HasHTMLTagName(u"fieldset")) {
    return !MatchesDisabled(element);
  }
  if (const HTMLElement* const custom =
          AsFormAssociatedCustomElement(element)) {
    return !custom->IsDisabledFormControl();
  }
  return false;
}

bool MatchesDisabled(const Element& element) {
  if (IsFormControl(element) || element.HasHTMLTagName(u"fieldset")) {
    return IsActuallyDisabled(element);
  }
  if (element.HasHTMLTagName(u"option")) {
    return static_cast<const HTMLOptionElement&>(element)
        .MatchesDisabledPseudoClass();
  }
  if (element.HasHTMLTagName(u"optgroup")) {
    return static_cast<const HTMLOptGroupElement&>(element)
        .MatchesDisabledPseudoClass();
  }
  if (const HTMLElement* const custom =
          AsFormAssociatedCustomElement(element)) {
    return custom->IsDisabledFormControl();
  }
  return false;
}

bool IsChecked(const Element& element) {
  if (element.HasHTMLTagName(u"input")) {
    // Blink's SelectorChecker never takes an input as both checked and
    // indeterminate.
    return IsInputChecked(element, InputType(element)) &&
           !IsIndeterminate(element);
  }
  return element.HasHTMLTagName(u"option") &&
         static_cast<const HTMLOptionElement&>(element).Selected();
}

bool IsDefault(const Element& element) {
  if (element.HasHTMLTagName(u"input")) {
    const std::u16string type = InputType(element);
    if (type == u"checkbox" || type == u"radio") {
      return HasAttribute(element, u"checked");
    }
    return (type == u"submit" || type == u"image") && IsDefaultButton(element);
  }
  if (element.HasHTMLTagName(u"button")) {
    return IsDefaultButton(element);
  }
  return element.HasHTMLTagName(u"option") &&
         static_cast<const HTMLOptionElement&>(element)
             .MatchesDefaultPseudoClass();
}

bool IsIndeterminate(const Element& element) {
  if (element.HasHTMLTagName(u"input")) {
    // CheckboxInputType's and RadioInputType's ShouldAppearIndeterminate().
    const std::u16string type = InputType(element);
    if (type == u"checkbox") {
      return AsInput(element).Indeterminate();
    }
    if (type == u"radio") {
      const std::optional<RadioGroup> group = RadioGroupOf(element);
      return group ? !group->checked : !AsInput(element).Checked();
    }
    return false;
  }
  return element.HasHTMLTagName(u"progress") &&
         !HasAttribute(element, u"value");
}

bool IsRequired(const Element& element) {
  if (element.HasHTMLTagName(u"input")) {
    return SupportsRequired(InputType(element)) &&
           HasAttribute(element, u"required");
  }
  return (element.HasHTMLTagName(u"select") ||
          element.HasHTMLTagName(u"textarea")) &&
         HasAttribute(element, u"required");
}

bool IsOptional(const Element& element) {
  if (element.HasHTMLTagName(u"input") || element.HasHTMLTagName(u"select") ||
      element.HasHTMLTagName(u"textarea")) {
    return !IsRequired(element);
  }
  return element.HasHTMLTagName(u"button");
}

bool IsReadWrite(const Element& element) {
  if (element.HasHTMLTagName(u"input")) {
    const std::u16string type = InputType(element);
    return (IsTextFieldType(type) || IsTemporalType(type)) &&
           !IsActuallyDisabled(element) && !HasAttribute(element, u"readonly");
  }
  if (element.HasHTMLTagName(u"textarea")) {
    return !IsActuallyDisabled(element) && !HasAttribute(element, u"readonly");
  }
  return element.IsHTMLElement() && IsEditableOrEditingHost(element);
}

bool IsReadOnly(const Element& element) {
  return element.IsHTMLElement() && !IsReadWrite(element);
}

bool IsPlaceholderShown(const Element& element) {
  return (element.HasHTMLTagName(u"input") ||
          element.HasHTMLTagName(u"textarea")) &&
         static_cast<const TextControlElement&>(element)
             .PlaceholderShouldBeVisible();
}

// :valid and :invalid, as Blink's SelectorChecker asks the element: a form,
// a form control that MatchesValidityPseudoClasses(), a candidate for
// constraint validation or a fieldset, and a form-associated custom element,
// by its IsValidElement(), which a form-associated custom element's
// ElementInternals answers. Nothing else matches either.
std::optional<bool> IsValidElementOf(const Element& element) {
  if (element.HasHTMLTagName(u"form")) {
    return static_cast<const HTMLFormElement&>(element).IsValidElement();
  }
  if (!element.IsHTMLElement()) {
    return std::nullopt;
  }
  const auto& html_element = static_cast<const HTMLElement&>(element);
  if (html_element.IsFormControlElement()) {
    const auto& control = static_cast<const HTMLFormControlElement&>(element);
    if (!control.MatchesValidityPseudoClasses()) {
      return std::nullopt;
    }
    return control.IsValidElement();
  }
  if (html_element.IsFormAssociatedCustomElement()) {
    return const_cast<HTMLElement&>(html_element)
        .EnsureElementInternals()
        .IsValidElement();
  }
  return std::nullopt;
}

bool IsValid(const Element& element) {
  return IsValidElementOf(element) == true;
}

bool IsInvalid(const Element& element) {
  return IsValidElementOf(element) == false;
}

// :user-invalid and :user-valid: a control with state's user validity, as
// HTMLFormControlElementWithState::MatchesUserInvalidPseudo() and
// MatchesUserValidPseudo() say. Nothing else matches either.
bool IsUserInvalid(const Element& element) {
  return element.IsHTMLElement() &&
         static_cast<const HTMLElement&>(element).IsFormControlElement() &&
         static_cast<const HTMLFormControlElement&>(element)
             .MatchesUserInvalidPseudo();
}

bool IsUserValid(const Element& element) {
  return element.IsHTMLElement() &&
         static_cast<const HTMLElement&>(element).IsFormControlElement() &&
         static_cast<const HTMLFormControlElement&>(element)
             .MatchesUserValidPseudo();
}

// :in-range and :out-of-range: an input's IsInRange() and IsOutOfRange().
bool IsInRange(const Element& element) {
  return element.HasHTMLTagName(u"input") &&
         static_cast<const HTMLInputElement&>(element).IsInRange();
}

bool IsOutOfRange(const Element& element) {
  return element.HasHTMLTagName(u"input") &&
         static_cast<const HTMLInputElement&>(element).IsOutOfRange();
}

bool IsDefined(const Element& element) {
  // Uncustomized or custom, as the element's custom element state says.
  return element.IsDefined();
}

bool IsOpen(const Element& element) {
  return (element.HasHTMLTagName(u"details") ||
          element.HasHTMLTagName(u"dialog")) &&
         HasAttribute(element, u"open");
}

bool IsModal(const Element& element) {
  return element.HasHTMLTagName(u"dialog") &&
         static_cast<const HTMLDialogElement&>(element).IsModal();
}

bool IsPopoverOpen(const Element& element) {
  return element.IsHTMLElement() &&
         static_cast<const HTMLElement&>(element).PopoverOpen();
}

bool IsDialogInTopLayer(const Element& element) {
  return IsModal(element) || element.GetDocument().IsLeavingTopLayer(
                                 element, TopLayerReason::kDialog);
}

bool IsPopoverInTopLayer(const Element& element) {
  return IsPopoverOpen(element) || element.GetDocument().IsLeavingTopLayer(
                                       element, TopLayerReason::kPopover);
}

bool IsInTopLayer(const Element& element) {
  return IsDialogInTopLayer(element) || IsPopoverInTopLayer(element);
}

bool IsTextField(const Element& element) {
  return element.HasHTMLTagName(u"input") &&
         IsTextFieldType(InputType(element));
}

bool IsRightToLeft(const Element& element) {
  bool goes_by_text = false;
  return IsRightToLeft(element, goes_by_text);
}

bool IsRightToLeft(const Element& element, bool& goes_by_text) {
  if (element.IsHTMLElement() && HasValidDir(element)) {
    const std::u16string& dir = *element.FindAttribute(u"dir");
    if (base::EqualsCaseInsensitiveASCII(dir, u"rtl")) {
      return true;
    }
    if (base::EqualsCaseInsensitiveASCII(dir, u"ltr")) {
      return false;
    }
    goes_by_text = true;
    return AutoDirectionIsRightToLeft(element);
  }
  if (element.HasHTMLTagName(u"bdi")) {
    goes_by_text = true;
    return AutoDirectionIsRightToLeft(element);
  }
  if (element.HasHTMLTagName(u"input") && InputType(element) == u"tel") {
    return false;
  }
  // Blink's ParentDirectionality(): the parent's, or a shadow root's host's.
  const Node* const parent = element.ParentNode();
  if (parent && parent->IsShadowRoot()) {
    return IsRightToLeft(*static_cast<const ShadowRoot*>(parent)->Host(),
                         goes_by_text);
  }
  return parent && parent->IsElementNode() &&
         IsRightToLeft(static_cast<const Element&>(*parent), goes_by_text);
}

std::u16string InheritedLanguage(const Element& element) {
  const QualifiedName xml_lang{
      .local_name = u"lang",
      .namespace_uri = std::u16string(html_names::kXmlNamespace)};
  // Up through the hosts of shadow roots too, as Blink's
  // ComputeInheritedLanguage() goes to each ParentOrShadowHostNode().
  for (const Node* node = &element; node;
       node = node->ParentOrShadowHostNode()) {
    if (node->IsDocumentNode()) {
      return DocumentContentLanguage(static_cast<const Document&>(*node))
          .value_or(u"");
    }
    if (!node->IsElementNode()) {
      continue;
    }
    const auto& current = static_cast<const Element&>(*node);
    if (const std::u16string* lang = current.FindAttribute(xml_lang)) {
      return *lang;
    }
    if (current.IsHTMLElement() ||
        current.NamespaceURI() == html_names::kSvgNamespace) {
      if (const std::u16string* lang = current.FindAttribute(u"lang")) {
        return *lang;
      }
    }
  }
  return std::u16string();
}

}  // namespace mitto::pseudo_class_state
