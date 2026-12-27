// This file is part of the WebKit project.
//
// Copyright (C) 2009 Michelangelo De Simone <micdesim@gmail.com>
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/base_text_input_type.cc

#include "mitto/dom/base_text_input_type.h"

#include <string>

#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_regexp.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/email_input_type.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// UTF-8 of `text`, for a console message.
std::string ToUtf8(std::u16string_view text) {
  return base::UTF16ToUTF8(text);
}

}  // namespace

BaseTextInputType::BaseTextInputType(Type type, HTMLInputElement& element)
    : TextFieldInputType(type, element) {}

BaseTextInputType::~BaseTextInputType() = default;

void BaseTextInputType::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(regexp_);
  TextFieldInputType::Trace(visitor);
}

bool BaseTextInputType::SupportsPlaceholder() const {
  return true;
}

bool BaseTextInputType::SupportsSelectionAPI() const {
  return true;
}

bool BaseTextInputType::IsAutoDirectionalityFormAssociated() const {
  return true;
}

bool BaseTextInputType::PatternMismatch(std::u16string_view value) const {
  if (IsEmailInputType() && GetElement().FindAttribute(u"multiple")) {
    for (const std::u16string_view piece :
         EmailInputType::ParseMultipleValues(value)) {
      if (PatternMismatchPerValue(piece)) {
        return true;
      }
    }
    return false;
  }
  return PatternMismatchPerValue(value);
}

int32_t BaseTextInputType::MaxLength() const {
  return GetElement().MaxLength();
}

bool BaseTextInputType::TooLong() const {
  const int32_t max = GetElement().MaxLength();
  // Return false for the default value or a value set by a script even if
  // it is longer than maxLength.
  return max >= 0 && GetElement().HasDirtyValue() &&
         GetElement().LastChangeWasUserEdit() &&
         GetElement().Value().length() > static_cast<size_t>(max);
}

bool BaseTextInputType::TooShort() const {
  const int32_t min = GetElement().MinLength();
  // Return false for the default value or a value set by a script even if
  // it is shorter than minLength.
  if (min <= 0 || !GetElement().HasDirtyValue() ||
      !GetElement().LastChangeWasUserEdit()) {
    return false;
  }
  // An empty string is excluded from minlength check.
  const size_t length = GetElement().Value().length();
  return length > 0 && length < static_cast<size_t>(min);
}

bool BaseTextInputType::PatternMismatchPerValue(
    std::u16string_view value) const {
  const std::u16string* const raw_pattern =
      GetElement().FindAttribute(u"pattern");
  const bindings::UnicodeMode unicode_mode =
      bindings::UnicodeMode::kUnicodeSets;
  // Empty values can't be mismatched.
  if (!raw_pattern || value.empty()) {
    return false;
  }
  if (!regexp_ || pattern_for_regexp_ != *raw_pattern) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    auto* const raw_regexp =
        bindings::MakeGarbageCollected<bindings::ScriptRegexp>(
            isolate, *raw_pattern,
            bindings::TextCaseSensitivity::kTextCaseSensitive,
            bindings::MultilineMode::kMultilineDisabled, unicode_mode);
    if (!raw_regexp->IsValid()) {
      if (Window* const window = GetElement().GetDocument().DefaultView()) {
        window->AddConsoleMessage(ConsoleLevel::kError,
                                  "Pattern attribute value " +
                                      ToUtf8(*raw_pattern) +
                                      " is not a valid regular expression: " +
                                      ToUtf8(raw_regexp->ExceptionMessage()));
      }
      regexp_ = raw_regexp;
      pattern_for_regexp_ = *raw_pattern;
      return false;
    }
    std::u16string pattern = u"^(?:";
    pattern += *raw_pattern;
    pattern += u")$";
    regexp_ = bindings::MakeGarbageCollected<bindings::ScriptRegexp>(
        isolate, pattern, bindings::TextCaseSensitivity::kTextCaseSensitive,
        bindings::MultilineMode::kMultilineDisabled, unicode_mode);
    pattern_for_regexp_ = *raw_pattern;
  } else if (!regexp_->IsValid()) {
    return false;
  }

  int match_length = 0;
  const int value_length = static_cast<int>(value.length());
  const int match_offset = regexp_->Match(value, 0, &match_length);
  const bool mismatched = match_offset != 0 || match_length != value_length;
  return mismatched;
}

}  // namespace mitto
