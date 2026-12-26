// Copyright (C) 2011 Nokia Inc. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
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
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_quote.h
// Upstream: third_party/blink/renderer/core/layout/layout_quote.cc
// Upstream: third_party/blink/renderer/platform/text/layout_locale.cc

#include "mitto/layout/layout_quote.h"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "third_party/icu/source/common/unicode/uenum.h"
#include "third_party/icu/source/common/unicode/uloc.h"
#include "third_party/icu/source/i18n/unicode/ulocdata.h"

namespace mitto {

namespace {

scoped_refptr<const QuotesData> GetQuotesDataForIcuLocale(const char* locale) {
  UErrorCode status = U_ZERO_ERROR;
  const std::unique_ptr<ULocaleData, decltype(&ulocdata_close)> data(
      ulocdata_open(locale, &status), &ulocdata_close);
  if (U_FAILURE(status)) {
    return nullptr;
  }
  constexpr std::array<ULocaleDataDelimiterType, 4> kTypes = {
      ULOCDATA_QUOTATION_START, ULOCDATA_QUOTATION_END,
      ULOCDATA_ALT_QUOTATION_START, ULOCDATA_ALT_QUOTATION_END};
  std::array<std::u16string, 4> marks;
  for (size_t i = 0; i < kTypes.size(); ++i) {
    // A mark of more than one character, such as one with a space, counts for
    // none.
    std::array<char16_t, 2> mark;
    const int32_t length = ulocdata_getDelimiter(
        data.get(), kTypes[i], mark.data(), mark.size(), &status);
    if (U_FAILURE(status) || length != 1) {
      return nullptr;
    }
    marks[i] = mark[0];
  }
  return base::MakeRefCounted<QuotesData>(std::vector<QuotesData::Pair>{
      {marks[0], marks[1]}, {marks[2], marks[3]}});
}

scoped_refptr<const QuotesData> GetQuotesDataForLanguage(
    std::string_view language) {
  UErrorCode status = U_ZERO_ERROR;
  const std::unique_ptr<UEnumeration, decltype(&uenum_close)> locales(
      uloc_openAvailableByType(ULOC_AVAILABLE_DEFAULT, &status), &uenum_close);
  if (U_FAILURE(status)) {
    return nullptr;
  }
  while (const char* const locale =
             uenum_next(locales.get(), nullptr, &status)) {
    if (U_FAILURE(status)) {
      return nullptr;
    }
    if (base::EqualsCaseInsensitiveASCII(locale, language)) {
      return GetQuotesDataForIcuLocale(locale);
    }
  }
  return nullptr;
}

// LayoutLocale::GetQuotesData().
scoped_refptr<const QuotesData> GetQuotesDataForLocale(
    const std::u16string& locale) {
  static base::NoDestructor<
      std::map<std::u16string, scoped_refptr<const QuotesData>>>
      cache;
  const auto [entry, is_new] = cache->try_emplace(locale);
  if (!is_new) {
    return entry->second;
  }
  // BCP 47 uses '-' as the delimiter but ICU uses '_'.
  // https://tools.ietf.org/html/bcp47
  std::string language = base::UTF16ToUTF8(locale);
  std::ranges::replace(language, '-', '_');
  // Try the exact locale first, then remove subtags one at a time.
  while (!language.empty()) {
    entry->second = GetQuotesDataForLanguage(language);
    const size_t separator = language.rfind('_');
    if (entry->second || separator == std::string::npos) {
      break;
    }
    language.resize(separator);
  }
  return entry->second;
}

scoped_refptr<const QuotesData> BasicQuotesData() {
  static const base::NoDestructor<scoped_refptr<const QuotesData>> quotes(
      base::MakeRefCounted<QuotesData>(
          std::vector<QuotesData::Pair>{{u"“", u"”"}, {u"‘", u"’"}}));
  return *quotes;
}

}  // namespace

LayoutQuote::LayoutQuote(Document& document, CssValueId quote)
    : LayoutInline(nullptr), quote_(quote) {
  AddType(kQuote);
  SetDocumentForAnonymous(document);
}

LayoutQuote::~LayoutQuote() = default;

const char* LayoutQuote::GetName() const {
  return "LayoutQuote";
}

void LayoutQuote::SetDepth(int depth) {
  depth_ = depth;
  UpdateText();
}

int LayoutQuote::GetNextDepth() const {
  return quote_ == CssValueId::kOpenQuote || quote_ == CssValueId::kNoOpenQuote
             ? depth_ + 1
             : std::max(0, depth_ - 1);
}

void LayoutQuote::StyleDidChange(const ComputedStyle* old_style,
                                 const ComputedStyle& new_style) {
  LayoutInline::StyleDidChange(old_style, new_style);
  UpdateText();
}

void LayoutQuote::UpdateText() {
  std::u16string text = ComputeText();
  if (text_ == text) {
    return;
  }

  text_ = std::move(text);

  if (LayoutTextFragment* const fragment = FindFragmentChild()) {
    fragment->SetStyle(base::WrapRefCounted(&Style()));
    fragment->SetContentString(*text_);
  } else {
    LayoutTextFragment* const new_fragment =
        LayoutTextFragment::CreateAnonymous(GetDocument(), *text_);
    new_fragment->SetStyle(base::WrapRefCounted(&Style()));
    AddChild(new_fragment);
  }
}

LayoutTextFragment* LayoutQuote::FindFragmentChild() const {
  // TODO(yosin): Once we support ::first-letter for <q>, we should change
  // this function. See http://crbug.com/1206577
  return DynamicTo<LayoutTextFragment>(LastChild());
}

std::u16string LayoutQuote::ComputeText() const {
  switch (quote_) {
    case CssValueId::kNoOpenQuote:
    case CssValueId::kNoCloseQuote:
      return std::u16string();
    case CssValueId::kCloseQuote:
      return std::u16string(GetQuotesData()->GetCloseQuote(depth_ - 1));
    case CssValueId::kOpenQuote:
      return std::u16string(GetQuotesData()->GetOpenQuote(depth_));
    default:
      NOTREACHED();
  }
}

scoped_refptr<const QuotesData> LayoutQuote::GetQuotesData() const {
  if (const QuotesData* const custom_quotes = Style().Quotes()) {
    return base::WrapRefCounted(custom_quotes);
  }
  if (const std::optional<std::u16string>& locale =
          Style().GetFontDescription().locale) {
    if (scoped_refptr<const QuotesData> quotes =
            GetQuotesDataForLocale(*locale)) {
      return quotes;
    }
  }
  return BasicQuotesData();
}

}  // namespace mitto
