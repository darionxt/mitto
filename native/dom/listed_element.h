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
// with its form owner. A form control, an object element and a
// form-associated custom element, whose ElementInternals it is
// (element_internals.h), are one. The form owner
// is the form that the parser associated it with, while it stays in that
// form's tree, else the form that its form attribute names by ID in its tree,
// while it is connected, else its nearest form ancestor; the form attribute
// observes its ID (id_target_observer.h). It is disabled by its disabled
// attribute or a disabled fieldset ancestor, unless it is in that fieldset's
// first legend.
//
// Constraint validation is Blink's too: whether the element is a candidate,
// the flags of its validity, its validation message, its custom error, and
// checkValidity() and reportValidity() with their invalid event. Blink keeps
// willValidate and the element's validity in caches, which it checks against
// what it would find again; a Page finds them again each time, as it does
// the disabled state, so nothing has to tell it of a change but a
// form-associated custom element, whose formDisabledCallback hears of one
// (DisabledStateMightBeChanged()). reportValidity()
// of an invalid element that no listener canceled scrolls to it, focuses it
// and shows Chrome's bubble in Blink, which a Page has none of (roadmap, M9).
// Form state restoration comes later.
//
// Upstream: third_party/blink/renderer/core/html/forms/listed_element.cc

#ifndef MITTO_DOM_LISTED_ELEMENT_H_
#define MITTO_DOM_LISTED_ELEMENT_H_

#include <string>
#include <vector>

#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;
class FormAttributeTargetObserver;
class FormData;
class HTMLElement;
class HTMLFormElement;
class Node;
class ValidityState;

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
  // Whether it is the ElementInternals of a form-associated custom element.
  virtual bool IsElementInternals() const;
  // Its entries of its form's entry list, as Blink's AppendToFormData() adds
  // them, which the form asks of it unless it is disabled: none, but for a
  // subclass with entries.
  virtual void AppendToFormData(FormData& form_data);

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
  // The element's disabled attribute was added or removed, or that of a
  // fieldset ancestor, or a fieldset ancestor's first legend changed, as
  // Blink's DisabledAttributeChanged() and AncestorDisabledStateWasChanged()
  // hear of it: only a form-associated custom element does anything with it.
  virtual void DisabledAttributeChanged();
  void AncestorDisabledStateWasChanged();

  // The validity attribute: the same ValidityState each time.
  ValidityState* Validity();

  // willValidate: whether the element is a candidate for constraint
  // validation, as Blink's RecalcWillValidate() finds it.
  virtual bool WillValidate() const;

  // The flags of the element's validity, as ValidityState gives them, which
  // a subclass with the constraint gives. They do not ask whether the element
  // is a candidate.
  virtual bool CustomError() const;
  virtual bool HasBadInput() const;
  virtual bool PatternMismatch() const;
  virtual bool RangeOverflow() const;
  virtual bool RangeUnderflow() const;
  virtual bool StepMismatch() const;
  virtual bool TooLong() const;
  virtual bool TooShort() const;
  virtual bool TypeMismatch() const;
  virtual bool ValueMissing() const;
  // None of the flags is set.
  bool Valid() const;

  using List = std::vector<cppgc::Persistent<ListedElement>>;

  // validationMessage: the custom error of a candidate, which a subclass
  // gives Chrome's message of its first flag besides.
  virtual std::u16string ValidationMessage() const;
  // setCustomValidity(): the custom error, with each CR LF and CR as an LF.
  void SetCustomValidity(const std::u16string& error);
  // checkValidity(): true for an element that is no candidate or is valid.
  // Otherwise false, after a cancelable invalid event at the element, which
  // adds the element to `unhandled_invalid_controls` if no listener canceled
  // it and the element is still connected in the same document.
  bool CheckValidity(List* unhandled_invalid_controls = nullptr);
  // reportValidity(): checkValidity(), and then, for an invalid element that
  // no listener canceled the event of, ShowValidationMessage().
  bool ReportValidity();

  // The element that Chrome's bubble of the validation message points at:
  // the element, or the anchor that ElementInternals's setValidity() gave.
  virtual Element& ValidationAnchor() const;
  // Blink's GetHostOrFocusDelegate(): the element, or its focusable area if
  // it is a shadow host that delegates the focus.
  Element& GetHostOrFocusDelegate() const;
  // Whether the anchor can have the focus, or else the element, or its
  // focusable area, can.
  bool ValidationAnchorOrHostIsFocusable() const;
  // Blink's ShowValidationMessage(): the anchor gets the focus, or else the
  // element or its focusable area. Chrome scrolls the anchor into view
  // first, which a Page does not do yet (roadmap, M9), and shows its bubble
  // after, which a Page has none of.
  void ShowValidationMessage();

  // Blink's IsValidElement(), for :valid and :invalid: no candidate, or
  // valid, which a fieldset answers for its controls.
  virtual bool IsValidElement() const;
  // Blink's IsNotCandidateOrValid(), which asks the element whether it is a
  // candidate, as output answers no.
  bool IsNotCandidateOrValid() const;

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
  // The disabled state may have changed, as Blink's
  // DisabledStateMightBeChanged() is told: after an insertion, a removal and
  // the changes above.
  virtual void DisabledStateMightBeChanged() {}
  // Whether a disabled fieldset ancestor disables it, but in that fieldset's
  // first legend, found again each time.
  bool HasDisabledFieldSetAncestor() const;
  // A subclass that keeps what it found of the fieldset ancestors, as Blink
  // keeps ancestor_disabled_state_, forgets it: on an insertion and a
  // fieldset's notice, and on a removal from `insertion_point` unless it
  // knew the element enabled outside a datalist, as Blink's RemovedFrom()
  // keeps that.
  virtual void ForgetAncestorDisabledState() {}
  // A subclass that keeps whether the element has its disabled attribute, as
  // Blink keeps is_element_disabled_, looks at it again: on
  // DisabledAttributeChanged() and AncestorDisabledStateWasChanged().
  virtual void RememberDisabledAttribute() {}
  virtual void ForgetAncestorDisabledStateOnRemoval(
      const Node& insertion_point);

  // Whether the element is a candidate as its willValidate says, which
  // IsNotCandidateOrValid() asks, as Blink's asks HTMLElement::willValidate():
  // WillValidate(), but for ElementInternals, whose target says.
  virtual bool ElementWillValidate() const;

  // Blink's RecalcWillValidate(): not in a datalist, not disabled and, for an
  // element whose readonly attribute bars it, not read-only. A subclass that
  // is never a candidate, or only of some types, says so.
  virtual bool RecalcWillValidate() const;
  // Whether the readonly attribute bars the element from constraint
  // validation, as it does an input's and a textarea's.
  virtual bool ReadOnlyPreventsConstraintValidation() const;
  // Whether the element has its readonly attribute, as Blink's is_readonly_
  // keeps it: ElementInternals counts it only once its target is
  // form-associated, as Blink's upgrade gives it the attribute only then.
  virtual bool IsReadOnly() const;

  const std::u16string& CustomValidationMessage() const {
    return custom_validation_message_;
  }
  // Blink's SetCustomValidationMessage(): the message, with each CR LF and CR
  // as an LF.
  void SetCustomValidationMessage(const std::u16string& message);

 private:
  void SetFormAttributeTargetObserver(FormAttributeTargetObserver* observer);
  void ResetFormAttributeTargetObserver();

  cppgc::Member<FormAttributeTargetObserver> form_attribute_target_observer_;
  cppgc::Member<HTMLFormElement> form_;
  cppgc::Member<ValidityState> validity_state_;
  std::u16string custom_validation_message_;
  bool form_was_set_by_parser_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_LISTED_ELEMENT_H_
