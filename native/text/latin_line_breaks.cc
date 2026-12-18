// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/text/latin_line_breaks.h"

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <memory>
#include <string_view>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/ptr_util.h"
#include "base/no_destructor.h"
#include "base/threading/thread_local.h"
#include "third_party/icu/source/common/unicode/brkiter.h"
#include "third_party/icu/source/common/unicode/locid.h"
#include "third_party/icu/source/common/unicode/unistr.h"

namespace mitto::text {

namespace {

constexpr char16_t kMaxAscii = 0x7F;

// Line breaking table for printable ASCII characters. Line breaking
// opportunities in this table are as below:
// - before opening punctuations such as '(', '<', '[', '{' after certain
//   characters (compatible with Firefox 3.6);
// - after '-' and '?' (backward-compatible, and compatible with Internet
//   Explorer).
// Please refer to <https://bugs.webkit.org/show_bug.cgi?id=37698> for line
// breaking matrixes of different browsers and the ICU standard.
class AsciiLineBreaks {
 public:
  consteval AsciiLineBreaks() {
    SetBefore('(', true);
    SetBefore('<', true);
    SetBefore('[', true);
    SetBefore('{', true);
    SetAfter('-', '-', true);
    SetAfter('?', '?', true);
    Set('-', '$', false);
    SetBefore('!', false);
    Set('?', '"', false);
    Set('?', '\'', false);
    SetBefore(')', false);
    SetBefore(',', false);
    SetBefore('.', false);
    SetBefore('/', false);
    // Whether a line breaks between '-' and a digit depends on what is before
    // them. See `LazyLineBreakIterator`.
    for (char16_t digit = '0'; digit <= '9'; ++digit) {
      Set('-', digit, false);
    }
    SetBefore(':', false);
    SetBefore(';', false);
    SetBefore('?', false);
    SetBefore(']', false);
    SetBefore('}', false);
    SetAfter('$', '$', false);
    SetAfter('\'', '\'', false);
    SetAfter('(', '(', false);
    SetAfter('/', '/', false);
    SetAfter('0', '9', false);
    SetAfter('<', '<', false);
    SetAfter('@', '@', false);
    SetAfter('A', 'Z', false);
    SetAfter('[', '[', false);
    SetAfter('^', '`', false);
    SetAfter('a', 'z', false);
    SetAfter('{', '{', false);
    SetAfter(0x7F, 0x7F, false);
  }

  bool IsBreakable(char16_t character, char16_t next) const {
    return pairs_[character - kFastLineBreakMinChar]
                 [next - kFastLineBreakMinChar];
  }

 private:
  static constexpr size_t kSize = kMaxAscii - kFastLineBreakMinChar + 1;

  constexpr void Set(char16_t character, char16_t next, bool is_breakable) {
    pairs_[character - kFastLineBreakMinChar][next - kFastLineBreakMinChar] =
        is_breakable;
  }
  // Before `next`, after every character.
  constexpr void SetBefore(char16_t next, bool is_breakable) {
    for (char16_t c = kFastLineBreakMinChar; c <= kMaxAscii; ++c) {
      Set(c, next, is_breakable);
    }
  }
  // After the characters from `first` to `last`, before every one.
  constexpr void SetAfter(char16_t first, char16_t last, bool is_breakable) {
    for (char16_t c = first; c <= last; ++c) {
      for (char16_t next = kFastLineBreakMinChar; next <= kMaxAscii; ++next) {
        Set(c, next, is_breakable);
      }
    }
  }

  std::array<std::array<bool, kSize>, kSize> pairs_{};
};

constexpr AsciiLineBreaks kAsciiLineBreaks;

// What ICU says of the other pairs.
class IcuLineBreaks {
 public:
  IcuLineBreaks() {
    UErrorCode status = U_ZERO_ERROR;
    // Blink's table is of English for text in every language.
    iterator_ = base::WrapUnique(
        icu::BreakIterator::createLineInstance(icu::Locale("en"), status));
    CHECK(U_SUCCESS(status) && iterator_);
  }

  bool IsBreakable(char16_t character, char16_t next) {
    State& state =
        pairs_[character - kFastLineBreakMinChar][next - kFastLineBreakMinChar];
    if (state == State::kUnknown) {
      icu::UnicodeString text(character);
      text.append(next);
      iterator_->setText(text);
      state =
          iterator_->isBoundary(1) ? State::kBreakable : State::kNotBreakable;
    }
    return state == State::kBreakable;
  }

 private:
  enum class State : uint8_t { kUnknown, kBreakable, kNotBreakable };
  static constexpr size_t kSize =
      kFastLineBreakMaxChar - kFastLineBreakMinChar + 1;

  std::unique_ptr<icu::BreakIterator> iterator_;
  std::array<std::array<State, kSize>, kSize> pairs_{};
};

}  // namespace

bool IsFastLineBreak(char16_t character, char16_t next) {
  DCHECK_GE(character, kFastLineBreakMinChar);
  DCHECK_LE(character, kFastLineBreakMaxChar);
  DCHECK_GE(next, kFastLineBreakMinChar);
  DCHECK_LE(next, kFastLineBreakMaxChar);
  if (character <= kMaxAscii && next <= kMaxAscii) {
    return kAsciiLineBreaks.IsBreakable(character, next);
  }
  static base::NoDestructor<base::ThreadLocalOwnedPointer<IcuLineBreaks>>
      icu_line_breaks;
  if (!icu_line_breaks->Get()) {
    icu_line_breaks->Set(std::make_unique<IcuLineBreaks>());
  }
  return icu_line_breaks->Get()->IsBreakable(character, next);
}

}  // namespace mitto::text
