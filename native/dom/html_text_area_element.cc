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

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_text_area_element.h"
#include "mitto/dom/child_list_mutation_scope.h"
#include "mitto/dom/document.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/text.h"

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
    : TextControlElement(document, u"textarea") {}

const bindings::WrapperTypeInfo* HTMLTextAreaElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLTextAreaElement::kWrapperTypeInfo;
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
  if (!is_dirty_) {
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
  // setTextContent(): no need to do anything if the text is identical *and*
  // there are no mutation observer listeners attached.
  if (Node* const child = FirstChild();
      child && !child->NextSibling() && child->IsTextNode() &&
      static_cast<Text*>(child)->Data() == default_value &&
      !default_value.empty() && !GetDocument().MayHaveMutationObservers()) {
    return;
  }
  // The DOM standard's "string replace all", one record for observers.
  const ChildListMutationScope mutation(*this);
  RemoveChildren();
  if (!default_value.empty()) {
    ParserAppendChild(Text::Create(GetDocument(), default_value));
  }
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

std::u16string HTMLTextAreaElement::InnerEditorValue() const {
  return Value();
}

uint32_t HTMLTextAreaElement::InnerEditorValueLength() const {
  return static_cast<uint32_t>(value_.length());
}

int32_t HTMLTextAreaElement::DefaultTabIndex() const {
  return 0;
}

bool HTMLTextAreaElement::IsLabelable() const {
  return true;
}

Node* HTMLTextAreaElement::CloneWithoutChildren(Document& document) const {
  Node* const copy = TextControlElement::CloneWithoutChildren(document);
  // The copy has the same name in the same namespace, so it is a textarea
  // too.
  auto* const textarea = static_cast<HTMLTextAreaElement*>(copy);
  textarea->SetValueCommon(Value(),
                           TextControlSetValueSelection::kSetSelectionToStart);
  textarea->is_dirty_ = is_dirty_;
  return copy;
}

}  // namespace mitto
