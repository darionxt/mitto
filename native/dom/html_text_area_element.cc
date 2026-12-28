// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/html_text_area_element.cc

#include "mitto/dom/html_text_area_element.h"

#include <algorithm>
#include <optional>
#include <string>

#include "base/check_op.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_text_area_element.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/document.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

constexpr uint32_t kDefaultRows = 2;
constexpr uint32_t kDefaultCols = 20;

inline uint32_t ComputeLengthForAPIValue(const std::u16string& text) {
  const size_t length = text.length();
  uint32_t crlf_count = 0;
  for (size_t i = 0; i < length; ++i) {
    if (text[i] == '\r' && i + 1 < length && text[i + 1] == '\n') {
      crlf_count++;
    }
  }
  return static_cast<uint32_t>(text.length()) - crlf_count;
}

// The first code units of `proposed_value` that `max_length` has room for, a CR
// LF counting as one, and no half of a surrogate pair at the end.
std::u16string SanitizeUserInputValue(const std::u16string& proposed_value,
                                      uint32_t max_length) {
  uint32_t submission_length = 0;
  size_t i = 0;
  for (; i < proposed_value.size(); ++i) {
    if (proposed_value[i] == '\r' && i + 1 < proposed_value.size() &&
        proposed_value[i + 1] == '\n') {
      continue;
    }
    ++submission_length;
    if (submission_length == max_length) {
      ++i;
      break;
    }
    if (submission_length > max_length) {
      break;
    }
  }
  if (i > 0 && U16_IS_LEAD(proposed_value[i - 1])) {
    --i;
  }
  return proposed_value.substr(0, i);
}

// WTF's NormalizeLineEndingsToLF(): each CR LF and each CR alone as an LF.
std::u16string NormalizeLineEndingsToLf(const std::u16string& text) {
  std::u16string result;
  result.reserve(text.length());
  for (size_t i = 0; i < text.length(); ++i) {
    if (text[i] == '\r') {
      result.push_back('\n');
      if (i + 1 < text.length() && text[i + 1] == '\n') {
        ++i;
      }
    } else {
      result.push_back(text[i]);
    }
  }
  return result;
}

// ParseAttribute()'s rows and cols: a number from 1 to 0x7fffffff, else the
// default.
uint32_t PositiveOr(const Element& element,
                    std::u16string_view name,
                    uint32_t default_value) {
  const std::u16string* const value = element.FindAttribute(name);
  const std::optional<uint32_t> number =
      value && !value->empty() ? ParseHTMLNonNegativeInteger(*value)
                               : std::nullopt;
  if (!number || *number <= 0 || *number > 0x7fffffffu) {
    return default_value;
  }
  return *number;
}

// ParseAttribute()'s wrap: also the values of a Netscape extension of
// HTML 3.0, which are deprecated.
bool HasHardWrap(const std::u16string* value) {
  return value && (base::EqualsCaseInsensitiveASCII(*value, u"physical") ||
                   base::EqualsCaseInsensitiveASCII(*value, u"hard") ||
                   base::EqualsCaseInsensitiveASCII(*value, u"on"));
}

// Element::SetUnsignedIntegralAttribute().
void SetUnsignedIntegralAttribute(Element& element,
                                  std::u16string_view name,
                                  uint32_t value,
                                  uint32_t default_value) {
  element.SetReflectedUnsignedIntegerAttribute(
      name, value > 0x7fffffffu ? default_value : value);
}

}  // namespace

// static
HTMLTextAreaElement* HTMLTextAreaElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLTextAreaElement>(document);
}

HTMLTextAreaElement::HTMLTextAreaElement(Document& document)
    : TextControlElement(document, u"textarea") {
  // DidAddUserAgentShadowRoot().
  EnsureUserAgentShadowRoot().ParserAppendChild(&CreateInnerEditorElement());
  AdjustPlaceholderBreakElement();
}

const bindings::WrapperTypeInfo* HTMLTextAreaElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLTextAreaElement::kWrapperTypeInfo;
}

void HTMLTextAreaElement::AttributeChanged(const QualifiedName& name,
                                           const std::u16string* old_value,
                                           const std::u16string* new_value) {
  TextControlElement::AttributeChanged(name, old_value, new_value);
  if (!name.namespace_uri &&
      (name.local_name == u"rows" || name.local_name == u"cols" ||
       name.local_name == u"wrap")) {
    SetNeedsLayoutForAttribute();
  }
}

void HTMLTextAreaElement::AccessKeyAction() {
  Focus(FocusParams(FocusTrigger::kUserGesture));
}

void HTMLTextAreaElement::ChildrenChanged(ChildrenChangeType type,
                                          Node& child,
                                          bool by_parser) {
  TextControlElement::ChildrenChanged(type, child, by_parser);
  // Blink tells the element once that all its children have gone, after the
  // last.
  if (IsRemovingAllChildren() && FirstChild()) {
    return;
  }
  if (is_dirty_) {
    SetInnerEditorValue(Value());
  } else {
    SetNonDirtyValue(DefaultValue(), TextControlSetValueSelection::kClamp);
  }
}

bool HTMLTextAreaElement::IsTextControl() const {
  return true;
}

std::u16string HTMLTextAreaElement::Value() const {
  return value_;
}

void HTMLTextAreaElement::SetValueForBinding(const std::u16string& value) {
  SetValue(value, TextControlSetValueSelection::kSetSelectionToEnd);
}

void HTMLTextAreaElement::SetValue(const std::u16string& value,
                                   TextControlSetValueSelection selection) {
  SetValueCommon(value, selection);
  is_dirty_ = true;
}

void HTMLTextAreaElement::SetNonDirtyValue(
    const std::u16string& value,
    TextControlSetValueSelection selection) {
  SetValueCommon(value, selection);
  is_dirty_ = false;
}

void HTMLTextAreaElement::SetValueCommon(
    const std::u16string& new_value,
    TextControlSetValueSelection selection) {
  // Code elsewhere normalizes line endings added by the user via the keyboard
  // or pasting.  We normalize line endings coming from JavaScript here.
  const std::u16string normalized_value = NormalizeLineEndingsToLf(new_value);

  // Return early because we don't want to trigger other side effects when the
  // value isn't changing. This is interoperable.
  if (normalized_value == Value()) {
    return;
  }

  const std::u16string old_value = Value();

  // selectionStart and selectionEnd values can be changed by
  // SetInnerEditorValue(). We need to get them before SetInnerEditorValue() to
  // clamp them later in a case of kClamp.
  const bool is_clamp = selection == TextControlSetValueSelection::kClamp;
  const uint32_t selection_start = is_clamp ? SelectionStart() : 0;
  const uint32_t selection_end = is_clamp ? SelectionEnd() : 0;

  value_ = normalized_value;
  SetInnerEditorValue(value_);
  PseudoStateChanged(CssPseudoType::kValid);
  PseudoStateChanged(CssPseudoType::kInvalid);

  // Programmatic value changes trigger a full-replace update so
  // OpaqueRange offsets are recomputed against the new text. Callers that
  // perform a targeted update (e.g., setRangeText) set the skip flag to
  // suppress this pass and prevent redundant notifications or offset
  // adjustments.
  if (!ShouldSkipNextSetValueAutoDiff()) {
    CommitProgrammaticOpaqueRangeEdit(
        old_value, /*old_sel_start=*/0u,
        /*old_sel_end=*/static_cast<uint32_t>(old_value.length()));
  }
  SetLastChangeWasNotUserEdit();
  UpdatePlaceholderVisibility();
  if (selection == TextControlSetValueSelection::kSetSelectionToEnd) {
    // Set the caret to the end of the text value except for initialize.
    const uint32_t end_of_string = static_cast<uint32_t>(value_.length());
    SetSelectionRange(end_of_string, end_of_string);
  } else if (selection == TextControlSetValueSelection::kSetSelectionToStart) {
    // Set the caret to the start of the text value.
    SetSelectionRange(0, 0);
  } else if (is_clamp) {
    const uint32_t end_of_string = static_cast<uint32_t>(value_.length());
    SetSelectionRange(std::min(end_of_string, selection_start),
                      std::min(end_of_string, selection_end));
  }
}

void HTMLTextAreaElement::SubtreeHasChanged() {
  AdjustPlaceholderBreakElement();
  SetValueBeforeFirstUserEditIfNotSet();
  value_ = InnerEditorValue();
  is_dirty_ = true;
  CheckIfValueWasReverted(Value());
  UpdatePlaceholderVisibility();
  PseudoStateChanged(CssPseudoType::kValid);
  PseudoStateChanged(CssPseudoType::kInvalid);
  PseudoStateChanged(CssPseudoType::kUserValid);
  PseudoStateChanged(CssPseudoType::kUserInvalid);
  CommitOpaqueRangeEdit();
}

std::u16string HTMLTextAreaElement::FilterBeforeTextInserted(
    const std::u16string& text) {
  if (!GetLayoutObject()) {
    return text;
  }
  const int32_t signed_max_length = MaxLength();
  if (signed_max_length < 0) {
    return text;
  }
  const uint32_t max_length = static_cast<uint32_t>(signed_max_length);

  const uint32_t current_length = ComputeLengthForAPIValue(InnerEditorValue());
  if (current_length + ComputeLengthForAPIValue(text) < max_length) {
    return text;
  }

  const uint32_t selection_length = LengthToReplace();
  DCHECK_GE(current_length, selection_length);
  const uint32_t base_length = current_length - selection_length;
  return SanitizeUserInputValue(
      text, max_length > base_length ? max_length - base_length : 0);
}

void HTMLTextAreaElement::SetFocused(bool now_focused, FocusType focus_type) {
  // As HTMLInputElement::SetFocused() has it, but before the change event, and
  // as it gets the focus too.
  if (UserHasEditedTheField()) {
    SetUserHasEditedTheFieldAndBlurred();
  }
  TextControlElement::SetFocused(now_focused, focus_type);
}

std::u16string HTMLTextAreaElement::DefaultValue() const {
  std::u16string value;

  // Since there may be comments, ignore nodes other than text nodes.
  for (Node* n = FirstChild(); n; n = n->NextSibling()) {
    if (n->IsTextNode()) {
      value += static_cast<Text*>(n)->Data();
    }
  }

  return value;
}

void HTMLTextAreaElement::SetDefaultValue(const std::u16string& default_value) {
  SetTextContent(default_value);
}

uint32_t HTMLTextAreaElement::TextLength() const {
  return ComputeLengthForAPIValue(value_);
}

uint32_t HTMLTextAreaElement::Cols() const {
  return PositiveOr(*this, u"cols", kDefaultCols);
}

void HTMLTextAreaElement::SetCols(uint32_t cols) {
  SetUnsignedIntegralAttribute(*this, u"cols", cols ? cols : kDefaultCols,
                               kDefaultCols);
}

uint32_t HTMLTextAreaElement::Rows() const {
  return PositiveOr(*this, u"rows", kDefaultRows);
}

void HTMLTextAreaElement::SetRows(uint32_t rows) {
  SetUnsignedIntegralAttribute(*this, u"rows", rows ? rows : kDefaultRows,
                               kDefaultRows);
}

std::u16string HTMLTextAreaElement::IDLExposedAutofillValue() const {
  return ExposedAutofillValue(*this, /*is_hidden_input=*/false);
}

void HTMLTextAreaElement::SetIDLExposedAutofillValue(
    const std::u16string& value) {
  SetAttributeWithoutValidation(u"autocomplete", value);
}

bool HTMLTextAreaElement::SupportsPlaceholder() const {
  return true;
}

void HTMLTextAreaElement::CreateInnerEditorElementIfNecessary() {
  NOTREACHED();
}

bool HTMLTextAreaElement::IsInnerEditorValueEmpty() const {
  return value_.empty();
}

Element* HTMLTextAreaElement::UpdatePlaceholderText() {
  const std::u16string* const text = FindAttribute(u"placeholder");
  if (!text) {
    if (Element* const placeholder = PlaceholderElement()) {
      placeholder->ParentNode()->ParserRemoveChild(*placeholder);
    }
    return nullptr;
  }
  Element& placeholder = EnsurePlaceholderElement(*InnerEditorElement());
  // https://html.spec.whatwg.org/multipage/form-elements.html#attr-textarea-placeholder
  placeholder.SetTextContent(NormalizeLineEndingsToLf(*text));
  return &placeholder;
}

int32_t HTMLTextAreaElement::DefaultTabIndex() const {
  return 0;
}

bool HTMLTextAreaElement::MayTriggerVirtualKeyboard() const {
  return true;
}

void HTMLTextAreaElement::UpdateSelectionOnFocus(
    SelectionBehaviorOnFocus behavior,
    const bindings::FocusOptions& options) {
  if (behavior == SelectionBehaviorOnFocus::kNone) {
    return;
  }
  RestoreCachedSelection();
  if (!options.prevent_scroll) {
    GetDocument().EnsureFrameSelection().RevealSelection();
  }
}

bool HTMLTextAreaElement::IsInteractiveContent() const {
  return true;
}

bool HTMLTextAreaElement::IsLabelable() const {
  return true;
}

void HTMLTextAreaElement::AppendToFormData(FormData& form_data) {
  if (const std::u16string* const name = FindAttribute(u"name");
      !name || name->empty()) {
    return;
  }

  // This may add a `style` attribute, which moves the others.
  GetDocument().UpdateStyleAndLayoutForNode(*this);

  form_data.AppendFromElement(*FindAttribute(u"name"),
                              HasHardWrap(FindAttribute(u"wrap"))
                                  ? ValueWithHardLineBreaks()
                                  : Value());
  if (const std::u16string* const dirname = FindAttribute(u"dirname")) {
    form_data.AppendFromElement(*dirname, DirectionForFormData());
  }
}

void HTMLTextAreaElement::ResetImpl() {
  SetNonDirtyValue(DefaultValue(),
                   TextControlSetValueSelection::kSetSelectionToEnd);
  ClearUserHasEditedTheField();
}

Node* HTMLTextAreaElement::CloneWithoutChildren(Document& document) const {
  Node* const copy = TextControlElement::CloneWithoutChildren(document);
  // The copy has the same name in the same namespace, so it is a textarea
  // too.
  auto* const textarea = static_cast<HTMLTextAreaElement*>(copy);
  textarea->SetValueCommon(Value(),
                           TextControlSetValueSelection::kSetSelectionToStart);
  textarea->is_dirty_ = is_dirty_;
  textarea->CopyUserEditStateFrom(*this);
  textarea->UpdatePlaceholderVisibility();
  return copy;
}

std::u16string HTMLTextAreaElement::ValidationMessage() const {
  if (!WillValidate()) {
    return std::u16string();
  }

  if (CustomError()) {
    return CustomValidationMessage();
  }

  if (ValueMissing()) {
    return Locale::DefaultLocale().QueryString(Locale::StringId::kValueMissing);
  }

  if (TooLong()) {
    return Locale::DefaultLocale().ValidationMessageTooLongText(
        Value().length(), MaxLength());
  }

  if (TooShort()) {
    return Locale::DefaultLocale().ValidationMessageTooShortText(
        Value().length(), MinLength());
  }

  return std::u16string();
}

bool HTMLTextAreaElement::TooLong() const {
  // Return false for the default value or value set by script even if it is
  // longer than maxLength.
  if (!WillValidate() || !LastChangeWasUserEdit()) {
    return false;
  }
  const int32_t max = MaxLength();
  return max >= 0 && Value().length() > static_cast<size_t>(max);
}

bool HTMLTextAreaElement::TooShort() const {
  // Return false for the default value or value set by script even if it is
  // shorter than minLength.
  if (!WillValidate() || !LastChangeWasUserEdit()) {
    return false;
  }
  // An empty string is excluded from minlength check.
  const int32_t min = MinLength();
  const size_t length = Value().length();
  return min > 0 && length > 0 && length < static_cast<size_t>(min);
}

bool HTMLTextAreaElement::ValueMissing() const {
  // For textarea elements, the value is missing only if it is mutable.
  // https://html.spec.whatwg.org/multipage/form-elements.html#attr-textarea-required
  return FindAttribute(u"required") && !IsDisabledFormControl() &&
         !FindAttribute(u"readonly") && Value().empty();
}

}  // namespace mitto
