// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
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
// The form element, as Blink's HTMLFormElement: its listed elements, those
// whose form owner it is (listed_element.h), in tree order, which its
// elements collection, its length and its indexed getter give
// (html_form_controls_collection.h), and its named getter, which gives the
// element of an ID or name, or a RadioNodeList of the name for more than one,
// or the element that last had the name while it stays associated, as
// Blink's past names map keeps it. Its images, those whose form owner it is,
// count for its named getter. reset() resets its controls, it constructs
// its entry list for `new FormData(form)` and its submission, with its
// formdata event, and it submits, as its submit buttons, submit() and
// requestSubmit() ask (form_submission.h).
//
// Upstream: third_party/blink/renderer/core/html/forms/html_form_element.cc

#ifndef MITTO_DOM_HTML_FORM_ELEMENT_H_
#define MITTO_DOM_HTML_FORM_ELEMENT_H_

#include <stdint.h>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mitto/dom/dom_token_list.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_element.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Event;
class FormData;
class FormSubmission;
class HTMLFormControlElement;
class HTMLFormControlsCollection;
class HTMLImageElement;
class HTMLInputElement;
class ListedElement;
class NodeList;
class Window;

class HTMLFormElement final : public HTMLElement {
 public:
  static HTMLFormElement* Create(Document& document);

  explicit HTMLFormElement(Document& document);
  ~HTMLFormElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  NamedItemType GetNamedItemType() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  DOMTokenList* RelList() {
    return EnsureTokenList(u"rel", DOMTokenList::SupportedTokens::kRel);
  }

  // The members of the interface beyond its reflected attributes, which an
  // attribute that is missing or that is not one of their values gives as
  // get, application/x-www-form-urlencoded and the document's URL.
  std::u16string Method() const;
  void SetMethod(const std::u16string& method);
  std::u16string Enctype() const;
  void SetEnctype(const std::u16string& enctype);
  std::u16string Encoding() const { return Enctype(); }
  void SetEncoding(const std::u16string& encoding) { SetEnctype(encoding); }
  std::u16string Action() const;
  void SetAction(const std::u16string& action);
  // The elements collection, the same object on every read.
  HTMLFormControlsCollection* Elements();
  // How many of its listed elements the collection lists.
  int32_t Length();
  Element* AnonymousIndexedGetter(uint32_t index);
  // The named getter, Blink's AnonymousNamedGetter(): the one element of an
  // ID or name, a RadioNodeList of the name for more, or the element of the
  // past names map, which a name that an element had gives while that
  // element stays associated.
  bindings::ScriptWrappable* AnonymousNamedGetter(const std::u16string& name);
  bool NamedPropertyQuery(const std::u16string& name);

  // A listed element or an image took it as its form owner, or left it.
  void Associate(ListedElement& element);
  void Disassociate(ListedElement& element);
  void Associate(HTMLImageElement& image);
  void Disassociate(HTMLImageElement& image);
  // The parser associated an element with it, which, once it has finished
  // parsing its children, may be outside it.
  void DidAssociateByParser();
  // The parser popped it.
  void FinishParsingChildren() { did_finish_parsing_children_ = true; }

  // Its listed elements and its images, in tree order, found again once a
  // tree changed, in its own subtree, or in its tree for elements that the
  // parser or a form attribute associated with it.
  const HeapVector<ListedElement>& ListedElements() const;
  const HeapVector<HTMLImageElement>& ImageElements() const;
  // The RadioNodeList of `name`, of its controls or of its images, the same
  // object while a page keeps it.
  NodeList* GetRadioNodeList(const std::u16string& name,
                             bool only_match_images);
  // Blink's RadioButtonGroupScope of a form: the radio buttons that have
  // joined its groups, in no order, each while the form stays its form
  // owner, wherever it is, which HTMLInputElement adds and removes. As Blink's
  // map of them by name, it knows each group by the name the button joined
  // with, which a button joins again whenever its name changes, so a group is
  // found without a look at the others.
  void AddRadioButton(HTMLInputElement& input);
  void RemoveRadioButton(HTMLInputElement& input);
  // The radio buttons that joined with `name`, in no order.
  HeapValueVector<cppgc::Member<HTMLInputElement>> RadioButtonsNamed(
      std::u16string_view name) const;
  // The button of the group of `name` that last got the focus, or null, as
  // Blink's LastFocusedButtonForGroup(): it knows that it is, and is the first
  // of its group's places, where MoveRadioButtonToFront() puts one.
  HTMLInputElement* LastFocusedRadioButton(std::u16string_view name) const;
  void MoveRadioButtonToFront(HTMLInputElement& input);
  // Whether the group of `name` has a radio button that is required and one
  // that is checked, as Blink's RadioButtonGroup keeps its required count and
  // its checked button: found again only after a change of the membership,
  // the attributes or the checkedness of the form's radio buttons, which they
  // tell RadioButtonChanged(), so a check of each button of a group looks at
  // the group once.
  struct RadioGroupState {
    bool has_required = false;
    bool has_checked = false;
  };
  RadioGroupState GetRadioGroupState(std::u16string_view name) const;
  void RadioButtonChanged() { ++radio_buttons_version_; }

  // The root of where its listed elements may be, Blink's
  // GetListedElementsScope(), but for those of ReferenceTargetScope().
  const Node& ListedElementsScope() const;

  // checkValidity() and reportValidity(): whether none of its submittable
  // elements is an invalid candidate, after a cancelable invalid event at
  // each that is, in tree order, as Blink's
  // CheckInvalidControlsAndCollectUnhandled() fires them. reportValidity()
  // then gives the focus to the first such element whose event no listener
  // canceled and that can have it, as ValidateInteractively() does.
  bool CheckValidity();
  bool ReportValidity();

  // reset(), as Blink's: a reset event that bubbles and that a listener may
  // cancel, then each form control's reset and each form-associated custom
  // element's formResetCallback, in tree order, for a form of a document
  // with a window and not in a reset already.
  void Reset();
  // The HTML Standard's constructing the entry list, as Blink's
  // ConstructEntryList(): the entries of each of its listed elements that is
  // not disabled, in tree order, in `encoding`, a canonical name, with
  // `submitter` the activated submit button for it, then the formdata event
  // with them; or null while it constructs one.
  FormData* ConstructEntryList(HTMLFormControlElement* submitter,
                               std::string_view encoding);

  // submit(), Blink's submitFromJavaScript(): the submission at once, with
  // neither validation nor submit event.
  void SubmitFromJavaScript();
  // requestSubmit(), with Blink's errors for a submitter that is not a
  // submit button or not this form's: as a submit button would.
  void RequestSubmit(HTMLElement* submitter,
                     bindings::ExceptionState& exception_state);
  // Blink's PrepareForSubmission(), which a submit button's activation runs
  // for `event`: unless a frame's sandbox withholds forms, the interactive
  // validation that novalidate and formnovalidate skip, then a submit event,
  // which a listener may cancel, at the form, then the submission, which
  // cancels the one that the form planned last if it still waits.
  void PrepareForSubmission(const Event* event,
                            HTMLFormControlElement* submitter);
  // Enter in one of its controls, whose `event` it is: a click of its first
  // submit button, or, from a control that can submit by itself,
  // `from_implicit_submission_trigger`, the submission of a form without a
  // submit button that has no other such control.
  void SubmitImplicitly(Event& event, bool from_implicit_submission_trigger);
  // Blink's IsValidElement(), for :valid and :invalid: none of its listed
  // elements is an invalid candidate.
  bool IsValidElement() const;

  // Node: the elements that the parser associated with it lose it if it
  // leaves their tree. The submit and reset events of a form inside it stop
  // here but in their capturing phase, so that no listener of it sees them,
  // as Blink's HandleLocalEvents() has it.
  void RemovedFrom(Node& insertion_point) override;
  void HandleLocalEvents(Event& event) override;
  // Element: an action that targets an insecure endpoint from a secure page,
  // unless upgrade-insecure-requests upgrades it, warns, as Blink's
  // ParseAttribute() asks MixedContentChecker::IsMixedFormAction().
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 private:
  // Blink's ValidateInteractively(): whether none of its submittable
  // elements is an invalid candidate, after the invalid events. Otherwise
  // the first invalid one whose event no listener canceled and that can have
  // the focus gets it (ShowValidationMessage()), and each of the others that
  // can't adds a console error, in a document that a frame shows.
  bool ValidateInteractively();
  // Blink's ScheduleFormSubmission(): the form's submission by `submitter`
  // for `event`, if the form is connected and neither constructs its entry
  // list nor submits already. A dialog submission closes the form's dialog; a
  // javascript: one, which form-action may refuse, navigates at once; any
  // other is planned for its target's frame, whose parse stops if the form
  // targets its own, and whose javascript: URLs that wait run no more.
  void ScheduleFormSubmission(const Event* event,
                              HTMLFormControlElement* submitter);
  void SubmitDialog(const FormSubmission& form_submission);

  // Fires the invalid events of CheckValidity(), adds the elements whose
  // event no listener canceled to `unhandled_invalid_controls`, if given, and
  // returns how many were invalid.
  int CheckInvalidControlsAndCollectUnhandled(
      std::vector<cppgc::Persistent<ListedElement>>*
          unhandled_invalid_controls);

  // The root of where its listed elements may be if it is a host's reference
  // target, the tree of the outermost such host, or null.
  const Node* ReferenceTargetScope() const;
  // GetNamedElements(): the elements of the name, or the past names map's.
  HeapValueVector<cppgc::Member<Element>> GetNamedElements(
      const std::u16string& name);
  Element* ElementFromPastNamesMap(const std::u16string& name) const;
  void AddToPastNamesMap(Element* element, const std::u16string& name);
  void RemoveFromPastNamesMap(const Element& element);

  cppgc::Member<HTMLFormControlsCollection> elements_;
  mutable HeapVector<ListedElement> listed_elements_;
  mutable std::optional<uint64_t> listed_elements_version_;
  mutable HeapVector<HTMLImageElement> image_elements_;
  mutable std::optional<uint64_t> image_elements_version_;
  // The past names map: each name, by its place in `past_name_elements_`,
  // which holds the element it last named, null once the element has left.
  std::map<std::u16string, size_t> past_names_;
  HeapVector<Element> past_name_elements_;
  HeapVector<HTMLInputElement> radio_buttons_;
  // The places in radio_buttons_ of the buttons that joined with each name.
  std::map<std::u16string, std::vector<size_t>, std::less<>>
      radio_button_places_;
  // The state of each group that was asked for, with the version of the
  // radio buttons it was found at.
  uint64_t radio_buttons_version_ = 1;
  mutable std::
      map<std::u16string, std::pair<uint64_t, RadioGroupState>, std::less<>>
          radio_group_states_;
  bool has_elements_associated_by_parser_ = false;
  bool has_elements_associated_by_form_attribute_ = false;
  bool did_finish_parsing_children_ = false;
  bool is_in_reset_function_ = false;
  bool is_constructing_entry_list_ = false;
  bool is_submitting_ = false;
  bool in_user_js_submit_event_ = false;
  // The submission that it planned last, which a new submission cancels if
  // it is still the one that its window plans.
  cppgc::WeakMember<Window> last_submission_window_;
  uint64_t last_submission_ = 0;
};

// The root of the tree that `node` is in, as Blink's
// NodeTraversal::HighestAncestorOrSelf() gives it.
const Node& HighestAncestorOrSelf(const Node& node);

}  // namespace mitto

#endif  // MITTO_DOM_HTML_FORM_ELEMENT_H_
