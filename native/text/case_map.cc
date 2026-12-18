// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/wtf/text/case_map.cc

#include "mitto/text/case_map.h"

#include <stddef.h>
#include <stdint.h>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/text/text_offset_map.h"
#include "third_party/icu/source/common/unicode/casemap.h"
#include "third_party/icu/source/common/unicode/edits.h"

namespace mitto::text {

namespace {

bool LocaleIdMatchesLang(std::string_view locale, std::string_view lang) {
  if (!base::StartsWith(locale, lang, base::CompareCase::INSENSITIVE_ASCII)) {
    return false;
  }
  if (locale.size() == lang.size()) {
    return true;
  }
  const char maybe_delimiter = locale[lang.size()];
  return maybe_delimiter == '-' || maybe_delimiter == '_' ||
         maybe_delimiter == '@';
}

const char* GetCaseMapLocale(std::string_view locale) {
  // Use the more optimized code path most of the time.
  //
  // Only Turkic (tr and az) languages and Lithuanian requires
  // locale-specific lowercasing rules. Even though CLDR has el-Lower,
  // it's identical to the locale-agnostic lowercasing. Context-dependent
  // handling of Greek capital sigma is built into the common lowercasing
  // function in ICU.
  //
  // Only Turkic (tr and az) languages, Greek and Lithuanian require
  // locale-specific uppercasing rules.
  if (LocaleIdMatchesLang(locale, "tr") || LocaleIdMatchesLang(locale, "az"))
      [[unlikely]] {
    return "tr";
  }
  if (LocaleIdMatchesLang(locale, "el")) [[unlikely]] {
    return "el";
  }
  if (LocaleIdMatchesLang(locale, "lt")) [[unlikely]] {
    return "lt";
  }
  return "";
}

}  // namespace

CaseMap::CaseMap(std::string_view locale) : locale_(GetCaseMapLocale(locale)) {}

std::u16string CaseMap::ToLower(std::u16string_view text,
                                TextOffsetMap* offset_map) const {
  return Convert(Type::kLower, text, offset_map);
}

std::u16string CaseMap::ToUpper(std::u16string_view text,
                                TextOffsetMap* offset_map) const {
  return Convert(Type::kUpper, text, offset_map);
}

std::u16string CaseMap::Convert(Type type,
                                std::u16string_view text,
                                TextOffsetMap* offset_map) const {
  DCHECK(!offset_map || offset_map->IsEmpty());
  if (text.empty()) {
    return std::u16string();
  }
  if (!*locale_ && base::IsStringASCII(text)) {
    return type == Type::kLower ? base::ToLowerASCII(text)
                                : base::ToUpperASCII(text);
  }
  const auto convert =
      type == Type::kLower ? &icu::CaseMap::toLower : &icu::CaseMap::toUpper;
  const int32_t length = base::checked_cast<int32_t>(text.size());
  std::u16string result(text.size(), u'\0');
  while (true) {
    UErrorCode status = U_ZERO_ERROR;
    icu::Edits edits;
    const int32_t result_length =
        convert(locale_, /*options=*/0, text.data(), length, result.data(),
                base::checked_cast<int32_t>(result.size()), &edits, status);
    const bool has_fitted = status != U_BUFFER_OVERFLOW_ERROR;
    CHECK(!has_fitted || U_SUCCESS(status));
    result.resize(base::checked_cast<size_t>(result_length));
    if (has_fitted) {
      if (offset_map) {
        offset_map->Append(edits);
      }
      return result;
    }
  }
}

}  // namespace mitto::text
