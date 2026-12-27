// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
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
// event handler content attribute runs in, and a button's or an input's
// popover target, which its activation shows or hides. Their own behaviour is
// in their classes.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element_with_state.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element_with_state.h

#ifndef MITTO_DOM_HTML_FORM_CONTROL_ELEMENT_H_
#define MITTO_DOM_HTML_FORM_CONTROL_ELEMENT_H_

#include <optional>
#include <string>

#include "base/memory/raw_ptr_exclusion.h"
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
  // Its form owner's, unless its own attribute has a value.
  std::u16string Autocapitalize() const final;

  // Whether :valid and :invalid match it, by IsValidElement(): a
  // candidate's, and a fieldset's.
  virtual bool MatchesValidityPseudoClasses() const;

  // The user validity of an input, a select and a textarea, Blink's
  // HTMLFormControlElementWithState: from a form's submission attempt on
  // (ForceUserValid()), or once the user has edited it and left it or
  // changed it, :user-valid and :user-invalid match as its validity says,
  // until a reset (ClearUserHasEditedTheField()).
  bool IsFormControlElementWithState() const;
  void ForceUserValid();
  bool UserHasEditedTheField() const {
    return interacted_state_ >= InteractedState::kInteractedAndStillFocused;
  }
  void SetUserHasEditedTheField();
  void ClearUserHasEditedTheField();
  void SetUserHasEditedTheFieldAndBlurred();
  // For a copy of `source`.
  void CopyInteractedStateFrom(const HTMLFormControlElement& source) {
    interacted_state_ = source.interacted_state_;
  }
  bool MatchesUserInvalidPseudo() const;
  bool MatchesUserValidPseudo() const;

  // Fire the trusted input and change events of what the user did to an
  // input, a select or a textarea.
  void DispatchInputEvent();
  void DispatchChangeEvent();

  // The HTML Standard's reset algorithm, which its form's reset() runs, as
  // Blink's Reset() runs its subclass's ResetImpl(): nothing, but for a
  // control with a value or a state to go back to, which forgets its user
  // validity too.
  void Reset() { ResetImpl(); }

  // A submit button, as Blink's CanBeSuccessfulSubmitButton() says, which
  // `new FormData(form, submitter)` takes, and whether it is the submitter
  // of the entry list that its form constructs now.
  virtual bool CanBeSuccessfulSubmitButton() const;
  virtual bool IsActivatedSubmit() const;
  virtual void SetActivatedSubmit(bool flag);
  // Blink's IsSuccessfulSubmitButton(): one that is not disabled.
  bool IsSuccessfulSubmitButton() const;
  // Whether Enter in it submits a form that has no submit button.
  virtual bool CanTriggerImplicitSubmission() const;
  // Blink's ResultForDialogSubmit(): what a dialog submission by it gives its
  // dialog, its value attribute, or none.
  virtual std::optional<std::u16string> ResultForDialogSubmit() const;

  // PopoverTargetAttributes' popoverTargetElement, which element reflection
  // gives.
  Element* PopoverTargetElement() const;
  void SetPopoverTargetElement(Element* element);
  // The popover that a click of the control shows or hides, or null.
  HTMLElement* TriggeredPopover() const { return GetPopoverTarget().popover; }
  // Whether it can show or hide a popover, as Blink's
  // SupportsPopoverTriggering() says: a button, and an input of a button
  // type.
  virtual bool SupportsPopoverTriggering() const;

  // Node's: Blink's popover invoker activation, which runs as its activation
  // behaviour with CleanUpActivationBehavior, unless the click was canceled
  // or handled, and as its DOMActivate's default handler without it.
  void RunActivationBehavior(Event& event,
                             EventDispatchHandlingState* state) override;
  void DefaultEventHandler(Event& event) override;

  // Node: disabled as ListedElement says.
  bool IsDisabledFormControl() const override;
  // Element: a form control can have the focus unless it is disabled, and
  // sequential navigation reaches it unless its tabindex is negative.
  FocusableState SupportsFocus() const override;
  bool IsKeyboardFocusable() const override;
  // No form control brings up a keyboard but those that type text.
  bool MayTriggerVirtualKeyboard() const override;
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

 private:
  // State machine that denotes whether the user made some manual modifications
  // to the field since page load or form reset. Used for
  // :user-valid/:user-invalid. The order of this enum matters:
  // kInteractedAndBlurred implies kInteractedAndStillFocused.
  enum class InteractedState {
    // kNotInteracted means that the user has not interacted with this element
    // since page load or since the owner form was reset.
    kNotInteracted = 0,
    // kInteractedAndStillFocused means that the user has interacted with this
    // element, but has not blurred the element yet. In this state,
    // :user-valid and :user-invalid should not match yet.
    kInteractedAndStillFocused = 1,
    // kInteractedAndBlurred is intended to signal that this element should be
    // eligible to match :user-valid/:user-invalid, and corresponds to "user
    // interacted" in HTML:
    // https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#user-interacted
    // This is set when the user edits an input and then blurs by focusing
    // something else, which may fire a change event, or when form submission
    // occurs.
    kInteractedAndBlurred = 2,
  };

  bool CanMatchUserValidity() const {
    return interacted_state_ == InteractedState::kInteractedAndBlurred ||
           force_user_valid_;
  }
  void UserValidityChanged();

  InteractedState interacted_state_ = InteractedState::kNotInteracted;
  // Flag that is set by form submission to force :user-valid/:user-invalid to
  // start applying regardless of the InteractedState.
  bool force_user_valid_ = false;

  // The popover target and what the popovertargetaction attribute asks of
  // it, as Blink's PopoverTargetElement keeps them, the command that does it.
  struct PopoverTarget {
    // On the stack, as each one is.
    RAW_PTR_EXCLUSION HTMLElement* popover = nullptr;
    CommandEventType action = CommandEventType::kNone;
  };

  // Blink's IsValidPopoverTrigger(): an enabled control in a tree that can
  // show or hide a popover, but not a submit button of a form.
  bool IsValidPopoverTrigger() const;
  // Blink's popoverTargetElement(): the popover that popovertarget names, or
  // its shadow root's reference target, with the command of
  // popovertargetaction, toggle-popover unless it says show or hide, for a
  // valid trigger, else none.
  PopoverTarget GetPopoverTarget() const;
  // Blink's HandlePopoverTriggering(): runs that command on the popover, as
  // a command of the popover's own does but with no CommandEvent, unless the
  // click came from inside the popover, inside this control.
  void HandlePopoverTriggering(Event& event);
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_FORM_CONTROL_ELEMENT_H_
