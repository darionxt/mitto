// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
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
// The button element, as Blink's HTMLButtonElement: a labelable form control
// with its type, its form attributes, its command attributes and its popover
// target. Its activation resets its form, runs its command or shows or hides
// its popover target, as Blink's does, though it submits no form yet.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_button_element.cc

#ifndef MITTO_DOM_HTML_BUTTON_ELEMENT_H_
#define MITTO_DOM_HTML_BUTTON_ELEMENT_H_

#include <stdint.h>

#include <string>

#include "mitto/dom/html_form_control_element.h"

namespace mitto {

class ComputedStyleBuilder;
class FormData;
class HTMLFormElement;
class HTMLSelectElement;

class HTMLButtonElement final : public HTMLFormControlElement {
 public:
  static HTMLButtonElement* Create(Document& document);

  explicit HTMLButtonElement(Document& document);
  ~HTMLButtonElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  // Element: the focus, whatever its tabindex, and a click.
  void AccessKeyAction() override;
  // Element: nothing holds it down any more.
  void DispatchBlurEvent(Element* new_focused_element,
                         FocusType type,
                         InputDeviceCapabilities* source_capabilities) override;

  int32_t DefaultTabIndex() const override;
  void AdjustStyle(ComputedStyleBuilder& builder) const override;

  // Node's: activation behaviour, as Blink's button has, which Blink runs
  // as RunActivationBehavior() with CleanUpActivationBehavior, and as its
  // DOMActivate's default handler without it.
  bool HasActivationBehavior() const override;
  void RunActivationBehavior(Event& event,
                             EventDispatchHandlingState* state) override;
  void DefaultEventHandler(Event& event) override;

  // ListedElement's and HTMLFormControlElement's: a submit button, but a
  // select's own button, with its name and value as the submitter.
  void AppendToFormData(FormData& form_data) override;
  bool CanBeSuccessfulSubmitButton() const override;
  bool IsActivatedSubmit() const override;
  void SetActivatedSubmit(bool flag) override;

  // The members of the interface beyond its reflected attributes.
  //
  // submit, reset or button: the type attribute's value in any case, else
  // button while a command or commandfor attribute came since the type
  // attribute last changed, as Blink's ParseAttribute() keeps type_, else
  // submit.
  std::u16string Type() const;
  void SetType(const std::u16string& type);
  std::u16string FormAction() const;
  void SetFormAction(const std::u16string& action);
  std::u16string FormEnctype() const;
  void SetFormEnctype(const std::u16string& enctype);
  std::u16string FormMethod() const;
  void SetFormMethod(const std::u16string& method);
  // CommandInvokerElement's: command, which HTMLElement::Command() gives,
  // and the commandfor element, which element reflection gives.
  void SetCommand(const std::u16string& command);
  Element* CommandForElement() const;
  void SetCommandForElement(Element* element);

  // HTMLElement's: a button is labelable, interactive content, and can invoke
  // commands, unless it is a submit button of a form, one with a form owner
  // and a type attribute that makes it submit, as Blink's
  // CanBeCommandInvoker() says.
  bool IsLabelable() const override;
  bool IsInteractiveContent() const override;
  bool CanBeCommandInvoker() const override;

  // HTMLFormControlElement's: a button can show or hide a popover.
  bool SupportsPopoverTriggering() const override;

  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 protected:
  // ListedElement: only a submit button is a candidate for constraint
  // validation.
  bool RecalcWillValidate() const override;

 private:
  // Blink's OwnerSelect(): the select whose button it is, its first element
  // child in menu-list mode.
  const HTMLSelectElement* OwnerSelect() const;
  // Blink's HandleButtonActivation(): what an enabled button of a form does
  // for its form, else its command. Returns whether it did either.
  bool HandleButtonActivation(Event& event);
  // The form's part of it, with Blink's console warnings: a submit button
  // takes the event as handled, as Blink's does once it has prepared the
  // submission, which comes with submission (runtime.md); a reset button
  // resets the form; and one whose command or commandfor attribute left it no
  // type does nothing. Returns whether it handled the event.
  bool HandleFormActivation(HTMLFormElement& form, Event& event);

  bool command_seen_ = false;
  bool is_activated_submit_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_BUTTON_ELEMENT_H_
