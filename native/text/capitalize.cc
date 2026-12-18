// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/capitalize.cc

#include "mitto/text/capitalize.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>

#include "base/numerics/safe_conversions.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "mitto/text/break_iterators.h"
#include "third_party/icu/source/common/unicode/brkiter.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::text {

namespace {

constexpr char16_t kNoBreakSpace = 0x00A0;

}  // namespace

std::u16string Capitalize(std::u16string_view text,
                          UChar32 previous_character) {
  // Replace &nbsp with a real space since ICU no longer treats &nbsp as a
  // word separator.
  std::u16string text_with_previous;
  base::WriteUnicodeCharacter(
      previous_character == kNoBreakSpace ? ' ' : previous_character,
      &text_with_previous);
  const size_t previous_length = text_with_previous.size();
  text_with_previous += text;
  std::ranges::replace(text_with_previous, kNoBreakSpace, u' ');

  std::u16string result(text);
  icu::BreakIterator* const iterator = WordBreakIterator(text_with_previous);
  for (int32_t word = iterator->first(); word != icu::BreakIterator::DONE;
       word = iterator->next()) {
    const size_t start = base::checked_cast<size_t>(word);
    if (start < previous_length || start >= text_with_previous.size()) {
      continue;
    }
    char16_t& character = result[start - previous_length];
    if (character != kNoBreakSpace) {
      character = static_cast<char16_t>(u_totitle(character));
    }
  }
  return result;
}

}  // namespace mitto::text
