// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
// Copyright (C) 2010, 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2009, 2010, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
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
// What an input element's type attribute makes of it, as Blink's InputType
// has it: the mode of its value IDL attribute and how a value is sanitized,
// whether it takes a placeholder or readonly, and what its value means as a
// number, and its part in constraint validation: which constraints apply to
// it, whether its value suffers from each, and Chrome's message for the
// first. The element keeps one object of a subclass for its type, and a new
// one when its type attribute names another. Of Blink's InputTypeView, the
// half that draws the control and handles its events, the same object has the
// default actions of keys and what typing makes of the value; nothing draws in
// a Page.
//
// Upstream: third_party/blink/renderer/core/html/forms/input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/input_type_view.h
// Upstream: third_party/blink/renderer/core/html/forms/input_type_view.cc
// Upstream: third_party/blink/renderer/core/html/forms/keyboard_clickable_input_type_view.cc

#ifndef MITTO_DOM_INPUT_TYPE_H_
#define MITTO_DOM_INPUT_TYPE_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/time/time.h"
#include "mitto/dom/decimal.h"
#include "mitto/dom/step_range.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyleBuilder;
class Event;
class FileList;
class FormData;
class HTMLInputElement;
class KeyboardEvent;
class ShadowRoot;
enum class TextControlSetValueSelection;
enum class TextFieldEventBehavior;

namespace bindings {
class ExceptionState;
}  // namespace bindings

class InputType : public cppgc::GarbageCollected<InputType> {
 public:
  enum class Type {
    kButton,
    kCheckbox,
    kColor,
    kDate,
    kDateTimeLocal,
    kEmail,
    kFile,
    kHidden,
    kImage,
    kMonth,
    kNumber,
    kPassword,
    kRadio,
    kRange,
    kReset,
    kSearch,
    kSubmit,
    kTelephone,
    kText,
    kTime,
    kURL,
    kWeek,
  };

  // The HTML Standard's modes of the value IDL attribute: the element's own
  // value, the value content attribute, that attribute or "on" without one,
  // and the names of the selected files.
  enum class ValueMode { kValue, kDefault, kDefaultOn, kFilename };

  static InputType* Create(HTMLInputElement& element,
                           std::u16string_view type_name);
  // The name of the type that a type attribute's value names, in lower case,
  // or "text" for none or for a type that Chrome does not have.
  static std::u16string_view NormalizeTypeName(const std::u16string* value);

  InputType(const InputType&) = delete;
  InputType& operator=(const InputType&) = delete;
  virtual ~InputType();

  virtual void Trace(cppgc::Visitor* visitor) const;

  Type type() const { return type_; }
  // The type's name, as the type IDL attribute gives it.
  std::u16string_view FormControlTypeAsString() const;

  bool IsButton() const {
    return type_ == Type::kButton || type_ == Type::kImage ||
           type_ == Type::kReset || type_ == Type::kSubmit;
  }
  bool IsColorInputType() const { return type_ == Type::kColor; }
  bool IsFileInputType() const { return type_ == Type::kFile; }
  bool IsHiddenInputType() const { return type_ == Type::kHidden; }
  bool IsImageInputType() const { return type_ == Type::kImage; }
  bool IsNumberInputType() const { return type_ == Type::kNumber; }
  bool IsRangeInputType() const { return type_ == Type::kRange; }
  bool IsKeyboardClickable() const {
    return IsButton() || IsColorInputType() || IsFileInputType();
  }
  bool IsBaseCheckableInputType() const {
    return type_ == Type::kCheckbox || type_ == Type::kRadio;
  }
  bool IsBaseTemporalInputType() const {
    return type_ == Type::kDate || type_ == Type::kDateTimeLocal ||
           type_ == Type::kMonth || type_ == Type::kTime ||
           type_ == Type::kWeek;
  }
  bool IsEmailInputType() const { return type_ == Type::kEmail; }
  bool IsPasswordInputType() const { return type_ == Type::kPassword; }
  bool IsTelephoneInputType() const { return type_ == Type::kTelephone; }
  bool IsBaseTextInputType() const {
    return type_ == Type::kEmail || type_ == Type::kPassword ||
           type_ == Type::kSearch || type_ == Type::kTelephone ||
           type_ == Type::kText || type_ == Type::kURL;
  }
  bool IsTextFieldInputType() const {
    return IsBaseTextInputType() || IsNumberInputType();
  }

  virtual ValueMode GetValueMode() const = 0;

  // The value that a proposed value becomes, by the HTML Standard's value
  // sanitization algorithm of the type.
  virtual std::u16string SanitizeValue(std::u16string_view proposed) const;
  // Adds the type's warning to the console of the element's document's window
  // for a value of its value content attribute, or one that a script sets,
  // that does not conform to the type, as Blink's WarnIfValueIsInvalid() does.
  // Only the types of numbers, colors, dates and times have one.
  virtual void WarnIfValueIsInvalid(std::u16string_view value) const;
  // Blink's WarnIfValueIsInvalidAndElementIsVisible(), for a value that a
  // script sets and a value content attribute that changes: the warning only
  // for an element with a computed style that is not visibility: hidden,
  // which a Page has none of until style comes (roadmap, M9), so it adds none.
  void WarnIfValueIsInvalidAndElementIsVisible(std::u16string_view value) const;
  // The value in the filename mode.
  virtual std::u16string ValueInFilenameValueMode() const;
  // Whether a script may set the value to `value`.
  virtual bool CanSetValue(std::u16string_view value);
  // Sets the value that SanitizeValue() gave, as a script's setting of the
  // value IDL attribute does, or a user's keys, which fire events.
  // `value_changed` says whether it differs from the value before.
  virtual void SetValue(const std::u16string& sanitized_value,
                        bool value_changed,
                        TextFieldEventBehavior event_behavior,
                        TextControlSetValueSelection selection);

  // The value as a text field shows it: a number's in the form of the locale.
  // Blink's email field shows the domains of its addresses in Unicode, which
  // takes the browser's rules against lookalikes, and a Page shows them as the
  // value has them.
  virtual std::u16string VisibleValue() const;
  // The value for what a user has typed into the inner editor, before and
  // after its sanitization, which leaves more to the user than a script's.
  virtual std::u16string ConvertFromVisibleValue(
      std::u16string_view visible) const;
  virtual std::u16string SanitizeUserInputValue(
      std::u16string_view proposed) const;
  // InputTypeView's part in typing: what of `text` a command may insert, which
  // is a line's and no more than the maxlength attribute lets in, and that a
  // command has changed the inner editor.
  virtual std::u16string FilterBeforeTextInserted(const std::u16string& text);
  virtual void SubtreeHasChanged();

  // Whether the element has parts in a shadow tree of the user agent's.
  virtual bool NeedsShadowSubtree() const;
  bool HasCreatedShadowSubtree() const { return has_created_shadow_subtree_; }
  // Makes that tree if it needs one and has none.
  void CreateShadowSubtreeIfNeeded();
  // What its view does when the element shows a value anew, once it has such a
  // tree.
  virtual void UpdateView();
  // The button of a file input that has its tree, or null.
  virtual HTMLInputElement* UploadButton() const;
  // The text of a button without a value attribute, or null.
  virtual std::optional<std::u16string> DefaultLabel() const;
  // Element::AdjustStyle() of the element.
  virtual void AdjustStyle(ComputedStyleBuilder& builder) const;
  // How many characters wide a text field is by default, and whether that is
  // the width of its text alone, beside its spin button.
  struct SizeWithDecoration {
    int size;
    bool includes_decoration;
  };
  virtual SizeWithDecoration GetSizeWithDecoration() const;

  // Whether the dir attribute's auto reads the element's value.
  virtual bool IsAutoDirectionalityFormAssociated() const;

  // The element's entries of its form's entry list (html_form_element.h), as
  // Blink's types give them: whether it has any, which needs a name but for
  // an image button; the name and the value, and the dirname attribute's
  // entry, or what the type gives instead.
  virtual bool IsFormDataAppendable() const;
  virtual void AppendToFormData(FormData& form_data) const;
  // Whether it is a submit button, a submit or an image button, which an
  // entry list may take as its submitter.
  virtual bool CanBeSuccessfulSubmitButton() const;
  // Blink's HandleDOMActivateEvent(), which the element's activation
  // behaviour runs: a reset button resets its form owner, and marks the event
  // handled. Submit and image buttons submit, which comes with submission.
  virtual void HandleDOMActivateEvent(Event& event);
  // InputTypeView's part in the keys that the element gets, which the types
  // that a user clicks by key have in Blink from
  // KeyboardClickableInputTypeView: Enter's keypress clicks a button, a file or
  // a color input, and Space holds it down until its keyup, which clicks it.
  virtual void HandleKeydownEvent(KeyboardEvent& event);
  virtual void HandleKeypressEvent(KeyboardEvent& event);
  virtual void HandleKeyupEvent(KeyboardEvent& event);
  // The search event of a search field, and nothing of another type.
  virtual void DispatchSearchEvent();
  // InputTypeView's, before the element's blur event.
  virtual void HandleBlurEvent() {}
  // InputTypeView's, for an event that nothing of the element has handled,
  // before the element's base class gets it.
  virtual void ForwardEvent(Event& event) {}
  // Whether `event`, which nothing has handled, submits the element's form, as
  // Enter's keypress does.
  virtual bool ShouldSubmitImplicitly(const Event& event) const;
  // Whether the element can show or hide a popover, as Blink's
  // SupportsPopoverTriggering() says: a button type's.
  virtual bool SupportsPopoverTriggering() const;
  // Whether the element is interactive content, as Blink's
  // IsInteractiveContent() says: every type's but hidden's.
  virtual bool IsInteractiveContent() const;
  // What a dialog submission by the element gives its dialog: its value
  // attribute, or none, as Blink's ResultForDialogSubmit() gives it.
  virtual std::optional<std::u16string> ResultForDialogSubmit() const;
  virtual bool SupportsPlaceholder() const;
  virtual bool SupportsReadOnly() const;
  // Whether the selection API applies: a text field's of the types text,
  // search, url, tel and password.
  virtual bool SupportsSelectionAPI() const;
  // Blink's ShouldRespectListAttribute() of each type: a text field's but a
  // password's, a date's or time's, a range's and a color's.
  bool ShouldRespectListAttribute() const;
  virtual bool IsCheckable() const;
  bool IsSteppable() const;

  // What a new min, max or step attribute does to the value, which only a
  // range's value follows, as Blink's
  // SanitizeValueInResponseToMinOrMaxAttributeChange() has it, and to what the
  // view shows, as its MinOrMaxAttributeChanged() and StepAttributeChanged()
  // have it.
  virtual void SanitizeValueInResponseToMinOrMaxAttributeChange();
  virtual void MinOrMaxAttributeChanged();
  virtual void StepAttributeChanged();
  // What a new multiple attribute does to the value, as the email type's
  // view has it.
  virtual void MultipleAttributeChanged();
  // What the view does as the value attribute changes, and as the element gets
  // disabled or enabled.
  virtual void ValueAttributeChanged();
  virtual void DisabledAttributeChanged();
  // What its view does once the list attribute names another <datalist>, or
  // the options of that one change.
  virtual void ListAttributeTargetChanged();
  // What its view does with a new src attribute, an attachment of a layout
  // object (HTMLInputElement::RequestAttach()), and the alt text or the image
  // that an image button shows, as only ImageInputType's view does anything
  // with them.
  virtual void SrcAttributeChanged();
  // The same for its alt attribute.
  virtual void AltAttributeChanged();
  virtual void OnAttach();
  virtual void EnsureFallbackContent();
  virtual void EnsurePrimaryContent();
  // The element's width and height with no layout box: 0 but for an image
  // button.
  virtual uint32_t Width() const;
  virtual uint32_t Height() const;

  // The files of a file input, which the others have none of: its FileList,
  // and taking `files` as its own, whether they differ from the ones before.
  virtual FileList* Files();
  virtual bool SetFiles(FileList* files);
  // What a copy of the element takes of the type's own state beyond the
  // value, as a file input's copy takes copies of its files.
  virtual void CopyNonAttributeProperties(const HTMLInputElement& source);

  // A number of the type's values, its range and its step, for the types
  // that are steppable, as Blink's CreateStepRange(), ParseToNumber() and
  // Serialize() have them.
  virtual StepRange CreateStepRange(AnyStepHandling any_step_handling) const;
  virtual Decimal ParseToNumber(std::u16string_view value,
                                const Decimal& default_value) const;
  virtual std::u16string Serialize(const Decimal& value) const;

  // valueAsDate and valueAsNumber of the type, as Blink's ValueAsDate(),
  // SetValueAsDate(), ValueAsDouble(), SetValueAsDouble() and
  // SetValueAsDecimal() have them: NaN for a type that has none, whose setters
  // throw Chrome's InvalidStateError. valueAsDate is milliseconds since the
  // epoch in UTC.
  virtual double ValueAsDate() const;
  virtual void SetValueAsDate(const std::optional<base::Time>& value,
                              bindings::ExceptionState& exception_state) const;
  virtual double ValueAsDouble() const;
  virtual void SetValueAsDouble(
      double value,
      bindings::ExceptionState& exception_state) const;
  virtual void SetValueAsDecimal(const Decimal& value,
                                 TextFieldEventBehavior event_behavior) const;
  // stepUp(n) and, with -n, stepDown(n), as Blink's StepUp() runs them for a
  // script, which fires no event.
  void StepUp(double n, bindings::ExceptionState& exception_state);
  // Whether the type has an allowed value step, and that step, as Blink's
  // GetAllowedValueStep() gives them.
  bool GetAllowedValueStep(Decimal* step) const;
  // ParseToNumber() of `value`, NaN for one that does not parse, as Blink's
  // ParseToNumberOrNaN().
  Decimal ParseToNumberOrNaN(std::u16string_view value) const;

  // Constraint validation, as Blink's InputType has it. Blink picks a type's
  // ValueMissing(), TypeMismatchFor() and PatternMismatch() with a switch on
  // the type, and a Page with a virtual function of the same subclasses.
  //
  // Whether the type is ever a candidate: all but the hidden type and the
  // buttons that submit nothing.
  virtual bool SupportsValidation() const;
  // Whether the required attribute applies: to a candidate but a color, a
  // range or a submit button.
  virtual bool SupportsRequired() const;
  virtual bool TypeMismatchFor(std::u16string_view value) const;
  virtual bool TypeMismatch() const;
  virtual bool ValueMissing(std::u16string_view value) const;
  virtual bool PatternMismatch(std::u16string_view value) const;
  // tooLong and tooShort, which only a value that the user edited is.
  virtual bool TooLong() const;
  virtual bool TooShort() const;
  // Whether the user has typed what is no value of the type.
  virtual bool HasBadInput() const;
  bool RangeUnderflow(std::u16string_view value) const;
  bool RangeOverflow(std::u16string_view value) const;
  // :in-range and :out-of-range, which a steppable type's value matches.
  bool IsInRange(std::u16string_view value) const;
  bool IsOutOfRange(std::u16string_view value) const;
  bool StepMismatch(std::u16string_view value) const;
  // validationMessage of a value with no custom error, as Blink's
  // ValidationMessage() picks the first flag: the empty string for a valid
  // one. Blink's second string, the title attribute of a pattern that the
  // bubble shows, a Page has no use for.
  std::u16string ValidationMessage() const;

 protected:
  // Space's keyup: a click, if the key has held the element down all along.
  void DispatchSimulatedClickIfActive(KeyboardEvent& event);

  // The step of a user's key from the value, or from 0 without one, once up or
  // down, as `n` is 1 or -1, which fires events.
  void StepUpFromLayoutObject(int n);

  // Blink's AddWarningToConsole(): `format` with the value, as Blink's
  // JSONValue::QuoteString() quotes it, in place of its "{}".
  void AddWarningToConsole(std::string_view format,
                           std::u16string_view value) const;
  // Uses up the user activation that a type needs to open its chooser as it is
  // activated, or warns with `message` and returns false without one.
  bool ConsumeActivationForChooser(std::string message) const;
  // The parts of the messages that a type gives, as Blink's InputType has
  // them.
  virtual std::u16string BadInputText() const;
  virtual std::u16string ValueNotEqualText(const Decimal& value) const;
  virtual std::u16string RangeOverflowText(const Decimal& maximum) const;
  virtual std::u16string RangeUnderflowText(const Decimal& minimum) const;
  virtual std::u16string ReversedRangeOutOfRangeText(
      const Decimal& minimum,
      const Decimal& maximum) const;
  virtual std::u16string RangeInvalidText(const Decimal& minimum,
                                          const Decimal& maximum) const;
  virtual std::u16string TypeMismatchText() const;
  virtual std::u16string ValueMissingText() const;
  // A value as the locale shows it: Blink's types of numbers, dates and times
  // format it for the locale (platform_locale.h), and the others leave it.
  virtual std::u16string LocalizeValue(std::u16string_view proposed) const;

  InputType(Type type, HTMLInputElement& element);

  HTMLInputElement& GetElement() const { return *element_; }

  // Fills `root`, the user agent's shadow root of the element, which is empty.
  virtual void CreateShadowSubtree(ShadowRoot& root);

  // Blink's CreateReversibleStepRange()-free part of CreateStepRange(): the
  // range from the element's min, max and step attributes, with the type's
  // defaults.
  StepRange CreateStepRange(AnyStepHandling any_step_handling,
                            const Decimal& step_base_default,
                            const Decimal& minimum_default,
                            const Decimal& maximum_default,
                            const StepRange::StepDescription& description,
                            bool supports_reversed_range = false) const;
  // The same for a type whose maximum may come before its minimum, as
  // Blink's CreateReversibleStepRange() makes it for time.
  StepRange CreateReversibleStepRange(
      AnyStepHandling any_step_handling,
      const Decimal& step_base_default,
      const Decimal& minimum_default,
      const Decimal& maximum_default,
      const StepRange::StepDescription& description) const;

 private:
  // Blink's ApplyStep(), which fires `beforeinput` first for a user's step.
  void ApplyStep(const Decimal& current,
                 bool current_was_invalid,
                 double count,
                 AnyStepHandling any_step_handling,
                 TextFieldEventBehavior event_behavior,
                 bindings::ExceptionState& exception_state);

  const Type type_;
  bool has_created_shadow_subtree_ = false;
  cppgc::Member<HTMLInputElement> element_;
};

}  // namespace mitto

#endif  // MITTO_DOM_INPUT_TYPE_H_
