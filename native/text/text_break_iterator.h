// Copyright (C) 2006 Lars Knoll <lars@trolltech.com>
// Copyright (C) 2007, 2011, 2012 Apple Inc. All rights reserved.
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
// Where a line of text may break, as CSS asks for it: by ICU's rules of a
// language, between any two letters, or between words alone.
//
// Upstream: third_party/blink/renderer/platform/text/text_break_iterator.h
// Upstream: third_party/blink/renderer/platform/text/layout_locale.h

#ifndef MITTO_TEXT_TEXT_BREAK_ITERATOR_H_
#define MITTO_TEXT_TEXT_BREAK_ITERATOR_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>

#include "mitto/text/break_iterators.h"
#include "mitto/text/character_break_iterator.h"

namespace mitto::text {

// A Unicode Line Break Word Identifier (key "lw".)
// https://www.unicode.org/reports/tr35/#UnicodeLineBreakWordIdentifier
enum class LineBreakType : uint8_t {
  kNormal,

  // word-break:break-all allows breaks between letters/numbers, but prohibits
  // break before/after certain punctuation.
  kBreakAll,

  // Allows breaks at every grapheme cluster boundary.
  // Terminal style line breaks described in UAX#14: Examples of Customization
  // http://unicode.org/reports/tr14/#Examples
  // CSS is discussing to add this feature crbug.com/720205
  // Used internally for word-break:break-word.
  kBreakCharacter,

  // word-break:keep-all doesn't allow breaks between all kind of
  // letters/numbers except some south east asians'.
  kKeepAll,

  // `lw=phrase`, which prioritize keeping natural phrases (of multiple words)
  // together when breaking.
  // https://www.unicode.org/reports/tr35/#UnicodeLineBreakWordIdentifier
  kPhrase,
};

// Determines break opportunities around collapsible space characters (space,
// newline, and tabulation characters.)
enum class BreakSpaceType : uint8_t {
  // Break after a run of white space characters.
  // This is the default mode, matching the ICU behavior.
  kAfterSpaceRun,

  // white-spaces:break-spaces allows breaking after any preserved white-space,
  // even when these are leading spaces so that we can avoid breaking
  // the word in case of overflow.
  kAfterEverySpace,
};

// Unicode Line Break Style Identifier (key "lb")
// https://www.unicode.org/reports/tr35/#UnicodeLineBreakStyleIdentifier
enum class LineBreakStrictness : uint8_t {
  kDefault,
  kNormal,
  kStrict,
  kLoose,
};

// Returns `locale` with the keywords that ask ICU for a strictness and for
// breaks between phrases. A locale that has keywords comes back as it is.
std::string LocaleWithBreakKeyword(const std::string& locale,
                                   LineBreakStrictness strictness,
                                   bool use_phrase);

class LazyLineBreakIterator {
 public:
  // `text` outlives this. `locale` is a language tag, or empty for none.
  explicit LazyLineBreakIterator(
      std::u16string_view text,
      std::string_view locale = {},
      LineBreakType break_type = LineBreakType::kNormal);
  // Create an instance with the same settings as `other`, except the text.
  LazyLineBreakIterator(const LazyLineBreakIterator& other,
                        std::u16string_view text);

  LazyLineBreakIterator(const LazyLineBreakIterator&) = delete;
  LazyLineBreakIterator& operator=(const LazyLineBreakIterator&) = delete;

  ~LazyLineBreakIterator();

  std::u16string_view Text() const { return text_; }

  void ResetTextAndReleaseIterator(std::u16string_view text,
                                   std::string_view locale);

  // Set the start offset. Text before this offset is disregarded. Properly
  // setting the start offset improves the performance significantly, because
  // ICU break iterator computes all the text from the beginning.
  uint32_t StartOffset() const { return start_offset_; }
  void SetStartOffset(uint32_t offset);

  const std::string& Locale() const { return locale_; }
  void SetLocale(std::string_view locale);

  LineBreakType BreakType() const { return break_type_; }
  void SetBreakType(LineBreakType break_type);
  BreakSpaceType BreakSpace() const { return break_space_; }
  void SetBreakSpace(BreakSpaceType break_space) { break_space_ = break_space; }
  LineBreakStrictness Strictness() const { return strictness_; }
  void SetStrictness(LineBreakStrictness strictness);

  // Enable/disable breaking at soft hyphens (U+00AD). Enabled by default.
  bool IsSoftHyphenEnabled() const { return !disable_soft_hyphen_; }
  void EnableSoftHyphen(bool value) { disable_soft_hyphen_ = !value; }

  bool IsBreakable(uint32_t offset) const;

  // Returns the break opportunity at or after |offset|.
  uint32_t NextBreakOpportunity(uint32_t offset) const;
  uint32_t NextBreakOpportunity(uint32_t offset, uint32_t length) const;

  // Returns the break opportunity at or before |offset|.
  uint32_t PreviousBreakOpportunity(uint32_t offset, uint32_t min = 0) const;

  static constexpr bool IsBreakableSpace(char16_t character) {
    return character == ' ' || character == '\t' || character == '\n';
  }

 private:
  struct Context;

  void ReleaseIterator() const;

  // The iterator over the text after the start offset, or null if ICU has none.
  icu::BreakIterator* GetIterator() const;

  template <LineBreakType, BreakSpaceType>
  uint32_t NextBreakablePosition(uint32_t pos, std::u16string_view text) const;
  template <LineBreakType>
  uint32_t NextBreakablePosition(uint32_t pos, std::u16string_view text) const;
  uint32_t NextBreakablePositionBreakCharacter(uint32_t pos) const;
  uint32_t NextBreakablePosition(uint32_t pos, uint32_t length) const;

  std::u16string_view text_;
  std::string locale_;
  mutable PooledLineBreakIterator iterator_;
  mutable std::optional<CharacterBreakIterator> character_iterator_;
  uint32_t start_offset_ = 0;
  LineBreakType break_type_;
  BreakSpaceType break_space_ = BreakSpaceType::kAfterSpaceRun;
  LineBreakStrictness strictness_ = LineBreakStrictness::kDefault;
  bool disable_soft_hyphen_ = false;
};

}  // namespace mitto::text

#endif  // MITTO_TEXT_TEXT_BREAK_ITERATOR_H_
