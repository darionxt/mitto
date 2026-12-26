// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: base/i18n/string_search.cc
// Upstream: third_party/blink/renderer/core/html/forms/type_ahead.cc

#include "mitto/dom/type_ahead.h"

#include <memory>
#include <string_view>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/xpath_util.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/uloc.h"
#include "third_party/icu/source/common/unicode/utypes.h"
#include "third_party/icu/source/i18n/unicode/ucol.h"
#include "third_party/icu/source/i18n/unicode/usearch.h"

namespace mitto {

namespace {

constexpr base::TimeDelta kTypeAheadTimeout = base::Seconds(1);

constexpr char16_t kNoBreakSpace = 0x00a0;

struct StringSearchDeleter {
  void operator()(UStringSearch* search) const { usearch_close(search); }
};

std::u16string_view StripLeadingWhiteSpace(std::u16string_view string) {
  size_t start = 0;
  while (start < string.size() && (string[start] == kNoBreakSpace ||
                                   xpath::IsSpaceOrNewline(string[start]))) {
    ++start;
  }
  return string.substr(start);
}

// String::StartsWithIgnoringCaseAndAccents(), by the search of base::i18n's
// StringSearchIgnoringCaseAndAccents().
bool StartsWithIgnoringCaseAndAccents(std::u16string_view text,
                                      std::u16string_view prefix) {
  UErrorCode status = U_ZERO_ERROR;
  const std::unique_ptr<UStringSearch, StringSearchDeleter> search(usearch_open(
      prefix.data(), base::checked_cast<int32_t>(prefix.size()), text.data(),
      base::checked_cast<int32_t>(text.size()), uloc_getDefault(),
      /*breakiter=*/nullptr, &status));
  // It opens for no empty string.
  if (!U_SUCCESS(status)) {
    return text.starts_with(prefix);
  }
  // Set comparison level to UCOL_PRIMARY to ignore secondary and tertiary
  // differences: accents and case.
  ucol_setStrength(usearch_getCollator(search.get()), UCOL_PRIMARY);
  usearch_reset(search.get());
  const int32_t index = usearch_first(search.get(), &status);
  return U_SUCCESS(status) && index == 0;
}

}  // namespace

TypeAhead::TypeAhead() = default;

TypeAhead::~TypeAhead() = default;

// static
bool TypeAhead::ShouldHandleKeyboardEvent(const KeyboardEvent& keyboard_event) {
  return keyboard_event.Type() == u"keypress" && !keyboard_event.CtrlKey() &&
         !keyboard_event.AltKey() && !keyboard_event.MetaKey() &&
         u_isprint(keyboard_event.CharCode());
}

int32_t TypeAhead::HandleEvent(const KeyboardEvent& event,
                               const HTMLSelectElement& select) {
  // A character beyond the first 0xffff is cut to 16 bits, as in Blink.
  const auto char_code = static_cast<char16_t>(event.CharCode());
  if (last_type_time_) {
    if (event.PlatformTimeStamp() < *last_type_time_) {
      return -1;
    }

    if (event.PlatformTimeStamp() - *last_type_time_ > kTypeAheadTimeout) {
      buffer_.clear();
    }
  } else {
    // If `last_type_time_` is null, there should be no type ahead session in
    // progress. Thus, `buffer_`, which represents a partial match, should be
    // empty.
    DCHECK(buffer_.empty());
  }
  last_type_time_ = event.PlatformTimeStamp();

  buffer_ += char_code;

  const int32_t option_count = select.OptionCount();
  if (option_count < 1) {
    return -1;
  }

  int32_t search_start_offset = 1;
  std::u16string prefix;
  if (char_code == repeating_char_) {
    // The user is likely trying to cycle through all the items starting
    // with this character, so just search on the character.
    prefix = char_code;
  } else {
    prefix = buffer_;
    if (buffer_.size() > 1) {
      repeating_char_ = 0;
      search_start_offset = 0;
    } else {
      repeating_char_ = char_code;
    }
  }

  const int32_t selected = select.IndexOfSelectedOption();
  int32_t index = (selected < 0 ? 0 : selected) + search_start_offset;
  index %= option_count;

  for (int32_t i = 0; i < option_count;
       ++i, index = (index + 1) % option_count) {
    const std::u16string option = select.OptionAtIndex(index);
    if (StartsWithIgnoringCaseAndAccents(StripLeadingWhiteSpace(option),
                                         prefix)) {
      return index;
    }
  }
  return -1;
}

bool TypeAhead::HasActiveSession(const KeyboardEvent& event) const {
  return last_type_time_ &&
         event.PlatformTimeStamp() - *last_type_time_ <= kTypeAheadTimeout;
}

void TypeAhead::ResetSession() {
  last_type_time_.reset();
  buffer_.clear();
}

}  // namespace mitto
