// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2008 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2005, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2008, 2009 Apple Inc. All rights reserved.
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
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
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
// The HTML Standard's HTMLInputElement, with its value in the mode of its
// type, which its InputType gives, the selection of a type that has the
// selection API (text_control_element.h), and the checkedness of a checkbox
// and a radio button and what a click does to them, as Blink's
// HTMLInputElement, CheckboxInputType and RadioInputType have it. The rest of
// a form control's behaviour comes with forms.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_input_element.h
// Upstream: third_party/blink/renderer/core/html/forms/html_input_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/text_field_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/checkbox_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/radio_input_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/radio_button_group_scope.cc

#ifndef MITTO_DOM_HTML_INPUT_ELEMENT_H_
#define MITTO_DOM_HTML_INPUT_ELEMENT_H_

#include <stddef.h>
#include <stdint.h>

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_ptr_exclusion.h"
#include "base/memory/raw_ref.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/text_control_element.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

class Decimal;
class FileList;
class FormData;
class HTMLDataListElement;
class HTMLFormElement;
class HTMLInputElement;
class ImageLoader;
class InputType;
class ListAttributeTargetObserver;
class OpaqueRange;

// While a form resets its controls, the radio button of each name of its
// groups that the reset has checked last, so that the next one it checks
// unchecks that one alone, as Blink's RadioButtonGroup knows its checked
// button, rather than looking at the whole group again. A form's reset()
// makes one (html_form_element.h).
class RadioButtonResetScope final {
 public:
  explicit RadioButtonResetScope(const HTMLFormElement& form);
  RadioButtonResetScope(const RadioButtonResetScope&) = delete;
  RadioButtonResetScope& operator=(const RadioButtonResetScope&) = delete;
  ~RadioButtonResetScope();

  // The innermost, or null.
  static RadioButtonResetScope* Current();

  // The scope's form, whose groups the radio buttons are in.
  const HTMLFormElement& Form() const { return *form_; }
  // The radio button of `name` that the reset checked last, kept while the
  // scope lasts, as the form holds it.
  cppgc::Persistent<HTMLInputElement>& CheckedButton(std::u16string_view name);

 private:
  // A scope lives on the stack, inside the one before it.
  RAW_PTR_EXCLUSION RadioButtonResetScope* const previous_;
  const raw_ref<const HTMLFormElement> form_;
  std::map<std::u16string, cppgc::Persistent<HTMLInputElement>, std::less<>>
      checked_;
};

class HTMLInputElement final : public TextControlElement {
 public:
  static HTMLInputElement* Create(Document& document);

  explicit HTMLInputElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  // Element: the focus, with a text field's text selected, and a click, but
  // nothing for a hidden one.
  void AccessKeyAction() override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface beyond its reflected attributes.
  //
  // The checkedness: until a script or a click sets it, it is whether the
  // element has the checked content attribute, which defaultChecked reflects,
  // and from then on what was set, as Blink's dirty checkedness has it.
  // Checking a radio button unchecks the others of its group.
  bool CheckedForBinding() const { return Checked(); }
  void SetCheckedForBinding(bool checked) { SetChecked(checked); }
  // The type that its type attribute names, in lower case, or "text" for
  // none or one that Chrome does not have; setting it sets the attribute.
  std::u16string Type() const;
  void SetType(const std::u16string& type);
  // The value in the mode of its type, and setting it as a script does,
  // which throws for a file input's value that is not empty.
  std::u16string ValueForBinding() const { return Value(); }
  void SetValueForBinding(const std::u16string& value,
                          bindings::ExceptionState& exception_state);
  // A file input's FileList, null for the other types; setting one makes it
  // the input's own, and null changes nothing.
  FileList* Files() const;
  void SetFiles(FileList* files);
  // The datalist that its list attribute names by ID in its tree, connected
  // or not, for a type that takes a list, or the host whose shadow root's
  // reference target that datalist is, as Blink's listForBinding() gives it,
  // and DataList(), the datalist itself.
  HTMLElement* ListForBinding() const;
  HTMLDataListElement* DataList() const;
  // Whether that datalist offers an option, one with a value that is not
  // disabled.
  bool HasValidDataListOptions() const;
  // Its list attribute may name another element, or that datalist's options
  // have changed.
  void ListAttributeTargetChanged();
  // isMutable(): neither disabled nor read-only, for a type that has
  // read-only.
  bool IsMutable() const;
  // showPicker(): Blink's checks, and the user activation that it consumes,
  // but no picker, which a Page has none of.
  void ShowPicker(bindings::ExceptionState& exception_state);
  // valueAsDate, a Date of the type's milliseconds in UTC or null, and
  // setting it from a Date, null or a Date of NaN, which empties the value,
  // with Blink's TypeError for anything else; valueAsNumber, NaN for a type
  // that has none, whose setter throws Blink's TypeError for an infinite
  // number; and stepUp() and stepDown(), as Blink's HTMLInputElement has
  // them.
  v8::Local<v8::Value> ValueAsDate() const;
  void SetValueAsDate(v8::Local<v8::Object> value,
                      bindings::ExceptionState& exception_state);
  double ValueAsNumber() const;
  void SetValueAsNumber(double new_value,
                        bindings::ExceptionState& exception_state);
  void StepUp(int32_t n, bindings::ExceptionState& exception_state);
  void StepDown(int32_t n, bindings::ExceptionState& exception_state);
  // The selection, null for a type without the selection API, whose setters
  // throw Blink's InvalidStateError, as do setSelectionRange() and
  // setRangeText(), and createValueRange() its NotSupportedError.
  std::optional<uint32_t> SelectionStartForBinding(
      bindings::ExceptionState& exception_state) const;
  std::optional<uint32_t> SelectionEndForBinding(
      bindings::ExceptionState& exception_state) const;
  std::optional<std::u16string> SelectionDirectionForBinding(
      bindings::ExceptionState& exception_state) const;
  void SetSelectionStartForBinding(std::optional<uint32_t> start,
                                   bindings::ExceptionState& exception_state);
  void SetSelectionEndForBinding(std::optional<uint32_t> end,
                                 bindings::ExceptionState& exception_state);
  void SetSelectionDirectionForBinding(
      const std::optional<std::u16string>& direction,
      bindings::ExceptionState& exception_state);
  void SetSelectionRangeForBinding(
      uint32_t start,
      uint32_t end,
      const std::optional<std::u16string>& direction,
      bindings::ExceptionState& exception_state);
  void SetRangeText(const std::u16string& replacement,
                    bindings::ExceptionState& exception_state);
  void SetRangeText(const std::u16string& replacement,
                    uint32_t start,
                    uint32_t end,
                    const std::u16string& selection_mode,
                    bindings::ExceptionState& exception_state);
  OpaqueRange* CreateValueRange(uint32_t start_offset,
                                uint32_t end_offset,
                                bindings::ExceptionState& exception_state);
  bool Indeterminate() const { return is_indeterminate_; }
  void SetIndeterminate(bool indeterminate);
  // The content attribute's positive integer up to 2147483647, else 20;
  // setting 0 throws.
  uint32_t Size() const;
  void SetSize(uint32_t size, bindings::ExceptionState& exception_state);
  std::u16string FormAction() const;
  void SetFormAction(const std::u16string& action);
  std::u16string FormEnctype() const;
  void SetFormEnctype(const std::u16string& enctype);
  std::u16string FormMethod() const;
  void SetFormMethod(const std::u16string& method);
  std::u16string IDLExposedAutofillValue() const;
  void SetIDLExposedAutofillValue(const std::u16string& value);
  // An image button's size, as ImageInputType gives it with no layout box: its
  // content attribute, else its image's natural size; 0 for any other type.
  uint32_t Width() const;
  void SetWidth(uint32_t width);
  uint32_t Height() const;
  void SetHeight(uint32_t height);

  // Node: its type's activation (InputType::HandleDOMActivateEvent()), as
  // Blink's RunActivationBehavior() runs it for a click no listener canceled.
  bool HasActivationBehavior() const override;
  EventDispatchHandlingState* LegacyPreActivationBehavior(
      Event& event) override;
  void RunActivationBehaviorBeforeDOMActivate(
      Event& event,
      EventDispatchHandlingState* state) override;
  void RunActivationBehavior(Event& event,
                             EventDispatchHandlingState* state) override;
  // Without CleanUpActivationBehavior, Blink runs the type's activation as
  // the default handler of its DOMActivate instead.
  void DefaultEventHandler(Event& event) override;
  // Element: tells the type first.
  void DispatchBlurEvent(Element* new_focused_element,
                         FocusType type,
                         InputDeviceCapabilities* source_capabilities) override;
  // HTMLFormControlElement: a text field's.
  bool CanTriggerImplicitSubmission() const override;
  bool IsRadioButton() const {
    return GetCheckableType() == CheckableType::kRadio;
  }

  // HTMLElement's and HTMLFormControlElement's, as its type says: whether it
  // is interactive content, and whether it can show or hide a popover.
  bool IsInteractiveContent() const override;
  bool SupportsPopoverTriggering() const override;
  // HTMLFormControlElement's, as its type gives it.
  std::optional<std::u16string> ResultForDialogSubmit() const override;

  // ListedElement's and HTMLFormControlElement's: its type's entries, for a
  // type that has any, and whether it is a submit button and the submitter.
  void AppendToFormData(FormData& form_data) override;
  bool CanBeSuccessfulSubmitButton() const override;
  bool IsActivatedSubmit() const override;
  void SetActivatedSubmit(bool flag) override;
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void DidNotifySubtreeInsertionsToDocument() override;
  void RemovedFrom(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;
  // Element's: the keyboard reaches a radio button only where it is checked,
  // or none of its group is that the keyboard reaches and the group's button
  // that last had the focus is no other, so that Tab leaves the group in one
  // move, as Blink's RadioInputType has it. Its group remembers a radio
  // button that gets the focus.
  bool IsKeyboardFocusable() const override;
  void SetFocused(bool now_focused, FocusType focus_type) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  int32_t DefaultTabIndex() const override;

  // ListedElement: an image button is not in the elements collection.
  bool IsEnumeratable() const override;
  // ListedElement: the constraints that the type applies to the value
  // (input_type.h), and the message of the first that it suffers from.
  bool TooLong() const override;
  bool TooShort() const override;
  bool HasBadInput() const override;
  bool TypeMismatch() const override;
  bool ValueMissing() const override;
  bool PatternMismatch() const override;
  bool RangeUnderflow() const override;
  bool RangeOverflow() const override;
  bool StepMismatch() const override;
  std::u16string ValidationMessage() const override;
  // :in-range and :out-of-range: a candidate of a steppable type whose value
  // is, or is not, within its range.
  bool IsInRange() const;
  bool IsOutOfRange() const;
  // HTMLElement: a hidden input is not labelable.
  bool IsLabelable() const override;

  // The value attribute, or "on" without one, the value of a checkbox or a
  // radio button in Blink's default/on mode, which the values of the other
  // types come with forms beside.
  std::u16string DefaultOnValue() const;

  // What the bindings, a click and the pseudo-classes read and set.
  bool Checked() const;
  void SetChecked(bool checked);

  // TextControlElement: a type of a text field, number among them, keeps a
  // selection. Before it has its inner editor, what that would hold is the
  // value as the type shows it.
  bool IsTextControl() const override;
  std::u16string InnerEditorValue() const override;
  uint32_t InnerEditorValueLength() const override;
  bool SupportsPlaceholder() const override;
  // What the element's tree, if it is there, shows of the value: the inner
  // editor holds it, but where it has what the user typed for it, which may be
  // no value, and the placeholder shows without one.
  void UpdateView();
  // The user agent's shadow root with the parts of the element, which this
  // makes if they are not there, or null for one that has none.
  ShadowRoot* EnsureShadowSubtree();
  // The value of a button, or what its type shows without a value attribute.
  std::u16string ValueOrDefaultLabel() const;
  // Where a range's value is between its minimum, 0, and its maximum, 1.
  Decimal RatioValue() const;
  // Element:
  void AdjustStyle(ComputedStyleBuilder& builder) const override;
  // What the type lets a command insert.
  std::u16string FilterBeforeTextInserted(const std::u16string& text) override;
  // ListedElement: a file input's button is disabled with it.
  void DisabledAttributeChanged() override;
  // Document::ProcessScheduledShadowTreeCreationsNow(): a text field gets its
  // shadow tree with its boxes. One that no one lays out or gives the focus
  // needs none.
  static void CreateScheduledShadowTrees(Document& document);

  // Element: a text field and a date or time brings up a keyboard, which
  // :focus-visible reads. A text field that takes the focus selects its text
  // or puts back its selection.
  bool MayTriggerVirtualKeyboard() const final;
  void UpdateSelectionOnFocus(SelectionBehaviorOnFocus behavior,
                              const bindings::FocusOptions& options) final;

  // The value in the mode of its type, as Blink's Value() gives it: its own
  // value, its value attribute (empty for none), that attribute or "on", or
  // the name of its first file.
  std::u16string Value() const override;
  // Blink's SetValue() with no event, as a script's setting of the value
  // does: the value sanitized, set as its type sets one, with the selection
  // at its end if it changed.
  void SetValue(const std::u16string& value) {
    SetValue(value, TextControlSetValueSelection::kSetSelectionToEnd);
  }
  void SetValue(const std::u16string& value,
                TextControlSetValueSelection selection) override;
  // SetValue() with the events of a user's edit.
  void SetValue(const std::u16string& value,
                TextFieldEventBehavior event_behavior) {
    SetValue(value, event_behavior,
             TextControlSetValueSelection::kSetSelectionToEnd);
  }
  void SetValue(const std::u16string& value,
                TextFieldEventBehavior event_behavior,
                TextControlSetValueSelection selection);
  void SetValueForUser(const std::u16string& value) {
    SetValue(value, TextFieldEventBehavior::kDispatchChangeEvent);
  }
  // Blink's SetNonAttributeValue(): its own value, now dirty.
  void SetNonAttributeValue(const std::u16string& sanitized_value);
  // The same for a user's edit, whose change event comes later.
  void SetNonAttributeValueByUserEdit(const std::u16string& sanitized_value);
  // Blink's SetNonDirtyValue(): SetValue(), and the value not dirty.
  void SetNonDirtyValue(const std::u16string& value);
  // Fires the search event of its type.
  void OnSearch();
  // Blink's SetValueFromRenderer(): its own value, dirty, set as the control
  // would set it, which typing does, and a new multiple attribute to an email
  // input.
  void SetValueFromRenderer(const std::u16string& value);
  // Whether a script or the control has set its own value since the value
  // attribute or a type change last did.
  bool HasDirtyValue() const { return has_dirty_value_; }
  // The value that `proposed` becomes by its type's value sanitization.
  std::u16string SanitizeValue(std::u16string_view proposed) const;
  // Its type, which the parser makes once it has set every attribute.
  InputType& GetInputType() const;

  // CreateElementFlags::ByParser(): its type waits for its attributes, as
  // Blink's InitializeTypeInParsing() has it, so that the value attribute is
  // sanitized for the type that the parser sets, whatever the order of the
  // attributes. The parser calls ParserDidSetAttributes() once it has set
  // them all.
  void SetCreatedByParser();
  void ParserDidSetAttributes();
  // Whether it has been a password field since it last stopped being a text
  // field, which turns spellcheck off by default, as Blink's
  // HasBeenPasswordField() has it.
  bool HasBeenPasswordField() const { return has_been_password_field_; }
  // The radio buttons of its group, itself among them: those of the same
  // name of no namespace, not empty, that have joined the group of its form
  // owner, wherever they are, or of its connected tree for one of no form,
  // as Blink's RadioButtonGroupScope keeps them, so the radio buttons of an
  // insertion join it one by one in tree order; or those of its tree with no
  // form, for one of neither. Selectors read the same group.
  std::vector<HTMLInputElement*> RadioButtonGroup();
  // The form whose radio button groups it has joined, or null.
  HTMLFormElement* RadioButtonGroupForm() const {
    return radio_button_group_form_.Get();
  }

  // Blink's image loader of an image button, which it keeps through changes
  // of type, made on first use.
  ImageLoader* GetImageLoader() const { return image_loader_.Get(); }
  ImageLoader& EnsureImageLoader();
  // What ImageLoader fires and asks of it, as Blink's HTMLImageLoader does of
  // an input: load and error, and its type's alt text or image.
  void DispatchLoadEvent();
  void DispatchErrorEvent();
  void EnsureFallbackContent();
  void EnsurePrimaryContent();
  // What an image button is without its image: the alt attribute, else title,
  // else value, else the locale's text, which is never empty.
  std::optional<std::u16string> AltText() const override;
  // Whether its type is image.
  bool IsImageButton() const;
  // The attachment of a layout object that Blink makes for a connected
  // element at its next layout tree update, as on insertion, a new type or a
  // new content, comes at its document's next layout tree update, once for
  // all asked since, as for the plugin elements (PluginUpdates), and loads
  // if the input is still connected then, in a laid out place of the flat
  // tree (InputType::OnAttach()).
  void RequestAttach();
  void DidAttachBoxes() override;
  void DidDetachBoxes() override;

 protected:
  void CreateInnerEditorElementIfNecessary() override;
  bool IsInnerEditorValueEmpty() const override;
  Element* UpdatePlaceholderText() override;
  void SubtreeHasChanged() override;
  // Node: a copy keeps the checkedness, whether it is dirty, and the
  // indeterminate flag, as Blink's CloneNonAttributePropertiesFrom() has it.
  Node* CloneWithoutChildren(Document& document) const override;
  // ListedElement: a candidate only of a type that supports validation.
  bool RecalcWillValidate() const override;
  // HTMLFormControlElement: Blink's ResetImpl(): the value attribute as its
  // own value, or no files, neither dirty, and the checked attribute as its
  // checkedness, not dirty.
  void ResetImpl() override;

 private:
  friend class HTMLFormElement;
  friend class PluginUpdates;
  // Its shadow tree starts with CreateInnerEditorElement().
  friend class TextFieldInputType;

  enum class CheckableType { kCheckbox, kRadio, kOther };

  // The memory of RadioButtonGroup, which its form keeps, or the document for
  // the groups of its tree: the button of the group that last got the focus, or
  // null; that this one is it, or is it no more; and UpdateCheckedState()'s
  // part, once its checkedness has changed: the group forgets its button if
  // this one is checked now, or if this one is that button.
  HTMLInputElement* LastFocusedRadioButtonOfGroup() const;
  void RememberAsLastFocusedRadioButton();
  void ForgetLastFocusedRadioButton();
  void UpdateLastFocusedRadioButton();

  // What its type attribute makes it, as far as checkedness goes.
  CheckableType GetCheckableType() const;
  // Blink's RadioInputType::CheckedRadioButtonForGroup().
  HTMLInputElement* CheckedRadioButtonForGroup();
  // The others of its group that are checked get unchecked, as Blink's
  // RadioButtonGroup::SetCheckedButton() and
  // RadioInputType::WillUpdateCheckedness() do once a radio button is checked.
  void UncheckOthersOfRadioButtonGroup();
  // Blink's AddToRadioButtonGroup(): a radio button joins the group of the
  // form it is in or of the tree it is connected to, on being inserted or on
  // a new name or type, and if it is checked, unchecks the one that was
  // checked there. Blink keeps no group for a radio button of neither.
  void AddToRadioButtonGroup();
  // Blink's RemoveFromRadioButtonGroup(): it leaves the group it joined, as
  // its form owner goes, or before a new name or type.
  void RemoveFromRadioButtonGroup();
  // ListedElement: it leaves its radio button group as its form owner goes,
  // and joins that of the new one, as Blink's WillChangeForm() and
  // DidChangeForm() have it.
  void WillChangeForm() override;
  void DidChangeForm() override;
  // Blink's DispatchInputAndChangeEventIfNeeded(): input, then change, at a
  // connected checkbox or a radio button that is checked.
  void DispatchInputAndChangeEventIfNeeded();
  // Blink's InvalidStateError for a type without the selection API.
  void ThrowDoesNotSupportSelection(
      bindings::ExceptionState& exception_state) const;
  // Blink's UpdateHasBeenPasswordField(), on a new type: a text field that
  // is or has been a password field.
  void UpdateHasBeenPasswordField();
  // Blink's UpdateType(): a new type for a new type attribute, and its value
  // carried over by the HTML Standard's steps for a change of type.
  void UpdateType();
  // What ParseAttribute() does on a new value, min, max, step or multiple
  // attribute, once it has its type: a value attribute is the value while
  // the value is not dirty, and a range's or an email input's value follows
  // the others.
  void ValueAttributeChanged(const QualifiedName& name);
  // Blink's ConvertSanitizedValueToStateValue(): the value of a value
  // attribute, sanitized, as the element's own value, which for an email
  // input has its domains in ASCII.
  std::u16string ConvertSanitizedValueToStateValue(
      const std::u16string& sanitized_value) const;

  // Document::ScheduleShadowTreeCreation(), for a connected text field that
  // has no tree, in a document that may have boxes, and
  // UnscheduleShadowTreeCreation().
  void ScheduleShadowTreeCreation();
  void UnscheduleShadowTreeCreation();
  // Blink's of these names: a connected one with a list attribute hears of
  // the elements of that ID in its tree.
  void SetListAttributeTargetObserver(ListAttributeTargetObserver* observer);
  void ResetListAttributeTargetObserver();

  // Its type, which the parser makes once it has set every attribute.
  cppgc::Member<InputType> input_type_;
  // Its place among its document's InputsWaitingForShadowTrees().
  std::optional<size_t> shadow_tree_creation_place_;
  // Its own value, the value of the value mode, and whether it is dirty.
  std::u16string non_attribute_value_;
  bool has_dirty_value_ = false;
  // Whether the inner editor may hold another text than the value gives.
  bool needs_to_update_view_value_ = true;
  bool is_checked_ = false;
  bool dirty_checkedness_ = false;
  bool is_indeterminate_ = false;
  bool is_activated_submit_ = false;
  // Whether it has joined the group of its form or its connected tree, and
  // not left both since.
  bool in_radio_button_group_ = false;
  // Whether it is the button that its group remembers as the last to get
  // the focus, as Blink's RadioButtonGroup keeps one: until a button of the
  // group is checked, it is unchecked, or it leaves the group.
  bool is_last_focused_radio_button_ = false;
  // The form whose radio button groups it has joined, the name it joined
  // with, its place among that form's radio buttons and its slot among those
  // of its name, which the form keeps.
  cppgc::Member<HTMLFormElement> radio_button_group_form_;
  std::u16string radio_button_group_name_;
  size_t radio_button_place_ = 0;
  size_t radio_button_group_slot_ = 0;
  bool has_been_password_field_ = false;
  cppgc::Member<ImageLoader> image_loader_;
  cppgc::Member<ListAttributeTargetObserver> list_attribute_target_observer_;
  // The attachment that RequestAttach() asked for, at the layout tree update.
  void AttachLayoutTree();

  // Whether an attachment waits in its document's layout tree update.
  bool attach_requested_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_INPUT_ELEMENT_H_
