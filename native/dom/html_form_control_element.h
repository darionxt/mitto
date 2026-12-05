// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
// The form controls' base, as Blink's HTMLFormControlElement: button,
// fieldset, input, output, select and textarea, each a listed element with
// its form owner (listed_element.h), which the form attribute of the bindings
// gives, disabled as ListedElement says, and the form owner whose scope an
// event handler content attribute runs in. Their own behaviour is in their
// classes; validation comes later.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element.cc

#ifndef MITTO_DOM_HTML_FORM_CONTROL_ELEMENT_H_
#define MITTO_DOM_HTML_FORM_CONTROL_ELEMENT_H_

#include <string>

#include "mitto/dom/html_element.h"
#include "mitto/dom/listed_element.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// Whether CleanUpActivationBehavior is on, as it is in Chrome 157, under
// which Blink runs a control's activation as its activation behaviour, and
// otherwise as the default handler of its DOMActivate.
bool CleanUpActivationBehaviorEnabled();

class HTMLFormControlElement : public HTMLElement, public ListedElement {
 public:
  ~HTMLFormControlElement() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // The form attribute of the bindings: the form owner, retargeted.
  HTMLElement* FormForBinding() const { return RetargetedForm(); }

  // ListedElement:
  const HTMLElement& ToHTMLElement() const override;
  bool IsEnumeratable() const override;

  // HTMLElement:
  ListedElement* ToListedElementOrNull() override;
  bool IsFormControlElement() const override;
  Element* FormOwner() const override;

  // Whether :valid and :invalid match it, by IsValidElement(): a
  // candidate's, and a fieldset's.
  virtual bool MatchesValidityPseudoClasses() const;

  // The HTML Standard's reset algorithm, which its form's reset() runs, as
  // Blink's Reset() runs its subclass's ResetImpl(): nothing, but for a
  // control with a value or a state to go back to.
  void Reset() { ResetImpl(); }

  // A submit button, as Blink's CanBeSuccessfulSubmitButton() says, which
  // `new FormData(form, submitter)` takes, and whether it is the submitter
  // of the entry list that its form constructs now.
  virtual bool CanBeSuccessfulSubmitButton() const;
  virtual bool IsActivatedSubmit() const;
  virtual void SetActivatedSubmit(bool flag);

  // Node: disabled as ListedElement says.
  bool IsDisabledFormControl() const override;
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;

  // Element: the form attribute finds the form owner again.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 protected:
  HTMLFormControlElement(Document& document, const std::u16string& local_name);

  virtual void ResetImpl() {}
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_FORM_CONTROL_ELEMENT_H_
