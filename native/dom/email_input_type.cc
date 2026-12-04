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
// Upstream: third_party/blink/renderer/core/html/forms/email_input_type.cc

#include "mitto/dom/email_input_type.h"

#include <stdint.h>

#include <algorithm>

#include "base/check.h"
#include "base/check_op.h"
#include "base/strings/string_util.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/platform_locale.h"
#include "third_party/icu/source/common/unicode/idna.h"
#include "third_party/icu/source/common/unicode/unistr.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

// https://html.spec.whatwg.org/C/#valid-e-mail-address
constexpr std::u16string_view kLocalPartCharacters =
    u"abcdefghijklmnopqrstuvwxyz0123456789!#$%&'*+/=?^_`{|}~.-";

// RFC5321 says the maximum total length of a domain name is 255 octets.
constexpr int32_t kMaximumDomainNameLength = 255;

// Use the same option as in url/url_canon_icu.cc
// TODO(crbug.com/40086853): Change the options now that IDNA2008NonTransitional
// is enabled.
constexpr int32_t kIdnaConversionOption = UIDNA_CHECK_BIDI;

// The pieces of `value` between `separator`s, empty ones too, as WTF's
// StringView::Split() gives them.
std::vector<std::u16string_view> Split(std::u16string_view value,
                                       char16_t separator) {
  std::vector<std::u16string_view> pieces;
  size_t start = 0;
  while (true) {
    const size_t end = value.find(separator, start);
    if (end == std::u16string_view::npos) {
      pieces.push_back(value.substr(start));
      return pieces;
    }
    pieces.push_back(value.substr(start, end - start));
    start = end + 1;
  }
}

bool IsHTMLLineBreak(char16_t c) {
  return c == '\n' || c == '\r';
}

bool ContainsOnlyAscii(std::u16string_view text) {
  return std::ranges::all_of(text, [](char16_t c) { return c < 0x80; });
}

bool IsInvalidLocalPartCharacter(char16_t ch) {
  if (ch >= 0x80) {
    return true;
  }
  return kLocalPartCharacters.find(base::ToLowerASCII(ch)) ==
         std::u16string_view::npos;
}

bool IsInvalidDomainCharacter(char16_t ch) {
  if (ch >= 0x80) {
    return true;
  }
  return !base::IsAsciiLower(ch) && !base::IsAsciiUpper(ch) &&
         !base::IsAsciiDigit(ch) && ch != '.' && ch != '-';
}

bool CheckValidDotUsage(std::u16string_view domain) {
  if (domain.empty()) {
    return true;
  }
  if (domain.front() == '.' || domain.back() == '.') {
    return false;
  }
  return domain.find(u"..") == std::u16string_view::npos;
}

// The index of the first character of `text` for which `invalid` holds, or
// npos.
template <typename Predicate>
size_t FindCharacter(std::u16string_view text, Predicate invalid) {
  for (size_t i = 0; i < text.size(); ++i) {
    if (invalid(text[i])) {
      return i;
    }
  }
  return std::u16string_view::npos;
}

// A label of the pattern's domain: [a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?,
// in either case.
bool IsValidDomainLabel(std::u16string_view label) {
  if (label.empty() || label.size() > 63 ||
      !base::IsAsciiAlphaNumeric(label.front()) ||
      !base::IsAsciiAlphaNumeric(label.back())) {
    return false;
  }
  return std::ranges::all_of(label, [](char16_t c) {
    return base::IsAsciiAlphaNumeric(c) || c == '-';
  });
}

}  // namespace

EmailInputType::EmailInputType(HTMLInputElement& element)
    : BaseTextInputType(Type::kEmail, element) {}

// static
std::vector<std::u16string_view> EmailInputType::ParseMultipleValues(
    std::u16string_view value) {
  return Split(value, ',');
}

// static
std::u16string EmailInputType::ConvertEmailAddressToAscii(
    std::u16string_view address) {
  if (ContainsOnlyAscii(address)) {
    return std::u16string(address);
  }

  const size_t at_position = address.find('@');
  if (at_position == std::u16string_view::npos) {
    return std::u16string(address);
  }

  const std::u16string_view host = address.substr(at_position + 1);
  const icu::UnicodeString idn_domain_name(false, host.data(),
                                           static_cast<int32_t>(host.size()));
  icu::UnicodeString domain_name;

  // Leak |idna| at the end.
  UErrorCode error_code = U_ZERO_ERROR;
  static const icu::IDNA* const idna =
      icu::IDNA::createUTS46Instance(kIdnaConversionOption, error_code);
  DCHECK(idna);
  icu::IDNAInfo idna_info;
  idna->nameToASCII(idn_domain_name, domain_name, idna_info, error_code);
  if (U_FAILURE(error_code) || idna_info.hasErrors() ||
      domain_name.length() > kMaximumDomainNameLength) {
    return std::u16string(address);
  }

  std::u16string ascii_email(address.substr(0, at_position + 1));
  ascii_email.append(domain_name.getBuffer(), domain_name.length());
  return IsValidEmailAddress(ascii_email) ? ascii_email
                                          : std::u16string(address);
}

// static
bool EmailInputType::IsValidEmailAddress(std::u16string_view address) {
  // The pattern, matched in full and in either case:
  // [a-z0-9!#$%&'*+/=?^_`{|}~.-]+@[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?
  // (?:\.[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?)*
  const size_t at = address.find('@');
  if (at == std::u16string_view::npos || at == 0) {
    return false;
  }
  for (const char16_t c : address.substr(0, at)) {
    if (kLocalPartCharacters.find(base::ToLowerASCII(c)) ==
        std::u16string_view::npos) {
      return false;
    }
  }
  for (const std::u16string_view label : Split(address.substr(at + 1), '.')) {
    if (!IsValidDomainLabel(label)) {
      return false;
    }
  }
  return true;
}

std::u16string EmailInputType::ConvertFromVisibleValue(
    std::u16string_view visible) const {
  const std::u16string sanitized_value = SanitizeValue(visible);
  if (!GetElement().FindAttribute(u"multiple")) {
    return ConvertEmailAddressToAscii(sanitized_value);
  }
  std::u16string builder;
  builder.reserve(sanitized_value.size());
  bool first = true;
  for (const std::u16string_view address :
       ParseMultipleValues(sanitized_value)) {
    if (!first) {
      builder.push_back(',');
    }
    first = false;
    builder.append(ConvertEmailAddressToAscii(address));
  }
  return builder;
}

bool EmailInputType::SupportsSelectionAPI() const {
  return false;
}

std::u16string EmailInputType::SanitizeValue(
    std::u16string_view proposed) const {
  std::u16string no_line_break_value;
  no_line_break_value.reserve(proposed.size());
  for (const char16_t c : proposed) {
    if (!IsHTMLLineBreak(c)) {
      no_line_break_value.push_back(c);
    }
  }
  if (!GetElement().FindAttribute(u"multiple")) {
    return std::u16string(StripHTMLSpaces(no_line_break_value));
  }
  std::u16string stripped_value;
  bool first = true;
  for (const std::u16string_view address :
       ParseMultipleValues(no_line_break_value)) {
    if (!first) {
      stripped_value.push_back(',');
    }
    first = false;
    stripped_value.append(StripHTMLSpaces(address));
  }
  return stripped_value;
}

void EmailInputType::MultipleAttributeChanged() {
  GetElement().SetValueFromRenderer(SanitizeValue(GetElement().Value()));
}

std::optional<std::u16string> EmailInputType::FindInvalidAddress(
    std::u16string_view value) const {
  if (value.empty()) {
    return std::nullopt;
  }
  if (!GetElement().FindAttribute(u"multiple")) {
    return IsValidEmailAddress(value)
               ? std::nullopt
               : std::optional<std::u16string>(std::u16string(value));
  }
  for (const std::u16string_view address : ParseMultipleValues(value)) {
    const std::u16string_view stripped = StripHTMLSpaces(address);
    if (!IsValidEmailAddress(stripped)) {
      return std::u16string(stripped);
    }
  }
  return std::nullopt;
}

bool EmailInputType::TypeMismatchFor(std::u16string_view value) const {
  return FindInvalidAddress(value).has_value();
}

bool EmailInputType::TypeMismatch() const {
  return TypeMismatchFor(GetElement().Value());
}

std::u16string EmailInputType::TypeMismatchText() const {
  const Locale& locale = Locale::DefaultLocale();
  const std::optional<std::u16string> found =
      FindInvalidAddress(GetElement().Value());
  DCHECK(found);
  const std::u16string invalid_address = found.value_or(std::u16string());
  if (invalid_address.empty()) {
    return locale.QueryString(Locale::StringId::kTypeMismatchEmailEmpty);
  }
  const std::u16string at_sign = u"@";
  const size_t at_index = invalid_address.find('@');
  if (at_index == std::u16string::npos) {
    return locale.QueryString(Locale::StringId::kTypeMismatchEmailNoAtSign,
                              at_sign, invalid_address);
  }
  // We check validity against an ASCII value because of difficulty to check
  // invalid characters. However we should show Unicode value, which a Page
  // cannot (see the header).
  const std::u16string& unicode_address = invalid_address;
  const std::u16string_view local_part =
      std::u16string_view(invalid_address).substr(0, at_index);
  const std::u16string_view domain =
      std::u16string_view(invalid_address).substr(at_index + 1);
  if (local_part.empty()) {
    return locale.QueryString(Locale::StringId::kTypeMismatchEmailEmptyLocal,
                              at_sign, unicode_address);
  }
  if (domain.empty()) {
    return locale.QueryString(Locale::StringId::kTypeMismatchEmailEmptyDomain,
                              at_sign, unicode_address);
  }
  size_t invalid_char_index =
      FindCharacter(local_part, IsInvalidLocalPartCharacter);
  if (invalid_char_index != std::u16string_view::npos) {
    const size_t char_length =
        U16_IS_LEAD(local_part[invalid_char_index]) ? 2 : 1;
    return locale.QueryString(
        Locale::StringId::kTypeMismatchEmailInvalidLocal, at_sign,
        local_part.substr(invalid_char_index, char_length));
  }
  invalid_char_index = FindCharacter(domain, IsInvalidDomainCharacter);
  if (invalid_char_index != std::u16string_view::npos) {
    const size_t char_length = U16_IS_LEAD(domain[invalid_char_index]) ? 2 : 1;
    return locale.QueryString(Locale::StringId::kTypeMismatchEmailInvalidDomain,
                              at_sign,
                              domain.substr(invalid_char_index, char_length));
  }
  if (!CheckValidDotUsage(domain)) {
    const size_t at_index_in_unicode = unicode_address.find('@');
    DCHECK_NE(at_index_in_unicode, std::u16string::npos);
    return locale.QueryString(
        Locale::StringId::kTypeMismatchEmailInvalidDots, u".",
        std::u16string_view(unicode_address).substr(at_index_in_unicode + 1));
  }
  if (GetElement().FindAttribute(u"multiple")) {
    return locale.QueryString(Locale::StringId::kTypeMismatchMultipleEmail);
  }
  return locale.QueryString(Locale::StringId::kTypeMismatchEmail);
}

}  // namespace mitto
