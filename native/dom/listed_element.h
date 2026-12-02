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
// The HTML Standard's listed elements, as Blink's ListedElement has them:
// the form-associated elements that a form's elements collection lists, each
// with its form owner. A form control, an object element and, with
// ElementInternals, a form-associated custom element are one. The form owner
// is the form that the parser associated it with, while it stays in that
// form's tree, else the form that its form attribute names by ID in its tree,
// while it is connected, else its nearest form ancestor; the form attribute
// observes its ID (id_target_observer.h). It is disabled by its disabled
// attribute or a disabled fieldset ancestor, unless it is in that fieldset's
// first legend. Constraint validation and form state restoration come later.
//
// Upstream: third_party/blink/renderer/core/html/forms/listed_element.cc

#ifndef MITTO_DOM_LISTED_ELEMENT_H_
#define MITTO_DOM_LISTED_ELEMENT_H_

#include <string>

#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class FormAttributeTargetObserver;
class HTMLElement;
class HTMLFormElement;
class Node;

class ListedElement : public cppgc::GarbageCollectedMixin {
 public:
  // The listed element that `element` is, or null.
  static ListedElement* From(Element& element);

  virtual ~ListedElement();

  void Trace(cppgc::Visitor* visitor) const override;

  // The element that it is, or for ElementInternals the element it is of.
  virtual const HTMLElement& ToHTMLElement() const = 0;
  HTMLElement& ToHTMLElement() {
    return const_cast<HTMLElement&>(
        static_cast<const ListedElement&>(*this).ToHTMLElement());
  }

  HTMLFormElement* Form() const { return form_.Get(); }
  // The form owner as the element's tree sees it, the host of the shadow
  // tree it is in for one in a shadow tree, as Blink's RetargetedForm()
  // retargets it, which the form attributes of the bindings give.
  HTMLElement* RetargetedForm() const;

  // Whether a form's elements collection lists it: all but an image button.
  virtual bool IsEnumeratable() const = 0;

  // The HTML Standard's "reset the form owner", as Blink's ResetFormOwner()
  // runs it.
  void ResetFormOwner();
  // The form that it belongs to left its tree: a form owner that is no
  // longer in the same tree goes.
  void FormRemovedFromTree(const Node& form_root);
  // The parser's form element pointer: the form, if connected, becomes its
  // form owner, which an insertion into the form's tree keeps.
  void AssociateByParser(HTMLFormElement* form);

  // The element's disabled attribute, or a disabled fieldset ancestor of
  // whose first legend it is not a descendant, as Blink's
  // IsActuallyDisabled() says, found again each time.
  bool IsActuallyDisabled() const;

  // The element's form attribute changed, or the first element of its ID in
  // the element's tree did.
  void FormAttributeChanged();
  void FormAttributeTargetChanged();

  // The element's InsertedInto(), RemovedFrom() and DidMoveToNewDocument()
  // call these, as Blink's HTMLFormControlElement does.
  void InsertedInto(Node& insertion_point);
  void RemovedFrom(Node& insertion_point);
  void DidMoveToNewDocument(Document& old_document);

 protected:
  ListedElement();

  void SetForm(HTMLFormElement* form);
  virtual void WillChangeForm() {}
  virtual void DidChangeForm() {}

 private:
  void SetFormAttributeTargetObserver(FormAttributeTargetObserver* observer);
  void ResetFormAttributeTargetObserver();

  cppgc::Member<FormAttributeTargetObserver> form_attribute_target_observer_;
  cppgc::Member<HTMLFormElement> form_;
  bool form_was_set_by_parser_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_LISTED_ELEMENT_H_
