// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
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
// The fieldset element, as Blink's HTMLFieldSetElement: a form control whose
// elements collection holds the listed elements under it, in tree order,
// which its disabled attribute disables but for those in its first legend,
// though not the fieldset itself, which :disabled matches all the same. A
// change of its disabled attribute, or of its legends, tells the
// form-associated custom elements under it, or under its legends, whose
// formDisabledCallback may hear of it, and takes the focus from a control that
// it leaves disabled.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_field_set_element.cc

#ifndef MITTO_DOM_HTML_FIELD_SET_ELEMENT_H_
#define MITTO_DOM_HTML_FIELD_SET_ELEMENT_H_

#include <string>

#include "mitto/dom/html_form_control_element.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLCollection;
class HTMLLegendElement;

class HTMLFieldSetElement final : public HTMLFormControlElement {
 public:
  static HTMLFieldSetElement* Create(Document& document);

  explicit HTMLFieldSetElement(Document& document);
  ~HTMLFieldSetElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface beyond its reflected attributes.
  std::u16string Type() const { return u"fieldset"; }
  // The same object on every read.
  HTMLCollection* Elements();

  // Its first legend child, which its disabled attribute leaves enabled.
  HTMLLegendElement* Legend() const;

  // Node: a fieldset is never disabled itself.
  bool IsDisabledFormControl() const override;
  // Element: focusable as an HTML element is, by a tabindex.
  FocusableState SupportsFocus() const override;
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;

  // Element's.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

  // HTMLFormControlElement and ListedElement: a fieldset is never a candidate
  // for constraint validation, and is valid for :valid and :invalid unless a
  // control in it is an invalid candidate.
  bool MatchesValidityPseudoClasses() const override;
  bool IsValidElement() const override;

 protected:
  bool RecalcWillValidate() const override;

 private:
  // Blink's InvalidateDescendantDisabledStateAndFindFocusedOne() in two parts,
  // as few pages have an element that hears of it. This one tells the
  // form-associated custom elements under `base` that the disabled state of an
  // ancestor changed.
  static void InvalidateDescendantDisabledState(Node& base);
  // The element under `base` that has the focus, if it is disabled, which
  // loses it at once.
  Element* FindDisabledFocusedElement(Node& base) const;

  cppgc::Member<HTMLCollection> elements_;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_FIELD_SET_ELEMENT_H_
