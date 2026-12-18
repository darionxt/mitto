// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/hyphenation.cc

#include "mitto/text/hyphenation.h"

#include <algorithm>
#include <ranges>

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/string_util.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::text {

// How to control hyphenating capitalized words is still under discussion.
// https://github.com/w3c/csswg-drafts/issues/5157
Hyphenation::Hyphenation(std::string_view locale)
    : hyphenate_capitalized_word_(
          !base::StartsWith(locale,
                            "en",
                            base::CompareCase::INSENSITIVE_ASCII)) {}

Hyphenation::~Hyphenation() = default;

void Hyphenation::SetLimits(uint32_t min_prefix_length,
                            uint32_t min_suffix_length,
                            uint32_t min_word_length) {
  min_prefix_length_ =
      min_prefix_length ? min_prefix_length : kDefaultMinPrefixLength;
  if (min_suffix_length) {
    min_suffix_length_ = min_suffix_length;
  } else {
    // If the `prefix` is given but the `suffix` is missing, the `suffix` is the
    // same as the `prefix`.
    min_suffix_length_ =
        min_prefix_length ? min_prefix_length : kDefaultMinSuffixLength;
  }
  min_word_length_ =
      std::max(min_word_length ? min_word_length : kDefaultMinWordLength,
               min_prefix_length_ + min_suffix_length_);
}

bool Hyphenation::ShouldHyphenateWord(std::u16string_view word) const {
  DCHECK_GE(MinWordLength(), 1u);
  if (word.size() < MinWordLength()) {
    return false;
  }
  // Avoid hyphenating capitalized words.
  return hyphenate_capitalized_word_ || !u_isupper(word.front());
}

uint32_t Hyphenation::FirstHyphenLocation(std::u16string_view text,
                                          uint32_t after_index) const {
  DCHECK_GE(MinPrefixLength(), 1u);
  after_index = std::max(after_index, MinPrefixLength() - 1);
  for (const uint32_t index : std::views::reverse(HyphenLocations(text))) {
    if (index > after_index) {
      return index;
    }
  }
  return 0;
}

std::vector<uint32_t> Hyphenation::HyphenLocations(
    std::u16string_view text) const {
  std::vector<uint32_t> locations;
  const uint32_t length = base::checked_cast<uint32_t>(text.size());
  if (length < MinWordLength()) {
    return locations;
  }
  DCHECK_GT(length, MinSuffixLength());
  uint32_t location = length - MinSuffixLength() + 1;
  while ((location = LastHyphenLocation(text, location)) >= MinPrefixLength()) {
    locations.push_back(location);
  }
  return locations;
}

}  // namespace mitto::text
