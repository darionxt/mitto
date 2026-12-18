// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where `hyphens: auto` may cut a word. The dictionaries that say so are no
// part of the Page yet (docs/runtime.md), so that no class here implements it.
//
// Upstream: third_party/blink/renderer/platform/text/hyphenation.h

#ifndef MITTO_TEXT_HYPHENATION_H_
#define MITTO_TEXT_HYPHENATION_H_

#include <stdint.h>

#include <string_view>
#include <vector>

namespace mitto::text {

// Where a word may take a hyphen, for `hyphens: auto`. A dictionary of one
// language derives from this and finds the places. There is none yet, so a line
// breaker gets no Hyphenation and breaks at soft hyphens only.
class Hyphenation {
 public:
  // `locale` is the language tag of the words.
  explicit Hyphenation(std::string_view locale);
  virtual ~Hyphenation();

  Hyphenation(const Hyphenation&) = delete;
  Hyphenation& operator=(const Hyphenation&) = delete;

  // Find the last hyphenation location before |before_index|.
  // Returns 0 if no hyphenation locations were found.
  virtual uint32_t LastHyphenLocation(std::u16string_view text,
                                      uint32_t before_index) const = 0;

  // Find the first hyphenation location after |after_index|.
  // Returns 0 if no hyphenation locations were found.
  virtual uint32_t FirstHyphenLocation(std::u16string_view text,
                                       uint32_t after_index) const;

  // Find all hyphenation locations in the reverse order.
  virtual std::vector<uint32_t> HyphenLocations(std::u16string_view text) const;

  // The minimum number of characters in the word / before the hyphen / after
  // the hyphen. `0` means that the UA chooses a value.
  uint32_t MinPrefixLength() const { return min_prefix_length_; }
  uint32_t MinSuffixLength() const { return min_suffix_length_; }
  uint32_t MinWordLength() const { return min_word_length_; }
  void SetLimits(uint32_t min_prefix_length,
                 uint32_t min_suffix_length,
                 uint32_t min_word_length);
  void ResetLimits() { SetLimits(0, 0, 0); }

 protected:
  bool ShouldHyphenateWord(std::u16string_view word) const;

 private:
  // The default values suggested by the spec:
  // https://drafts.csswg.org/css-text-4/#propdef-hyphenate-limit-chars
  static constexpr uint32_t kDefaultMinPrefixLength = 2;
  static constexpr uint32_t kDefaultMinSuffixLength = 2;
  static constexpr uint32_t kDefaultMinWordLength = 5;
  static_assert(kDefaultMinWordLength >=
                kDefaultMinPrefixLength + kDefaultMinSuffixLength);

  const bool hyphenate_capitalized_word_;
  uint32_t min_prefix_length_ = kDefaultMinPrefixLength;
  uint32_t min_suffix_length_ = kDefaultMinSuffixLength;
  uint32_t min_word_length_ = kDefaultMinWordLength;
};

}  // namespace mitto::text

#endif  // MITTO_TEXT_HYPHENATION_H_
