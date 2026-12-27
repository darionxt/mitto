// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/text/backspace_boundary.h"

#include <stdint.h>

#include "base/check_op.h"
#include "base/notreached.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::text {

namespace {

constexpr UChar32 kZeroWidthJoiner = 0x200D;
constexpr UChar32 kCombiningEnclosingKeycap = 0x20E3;
constexpr UChar32 kCancelTag = 0xE007F;

bool IsRegionalIndicator(UChar32 code_point) {
  return code_point >= 0x1F1E6 && code_point <= 0x1F1FF;
}

bool IsModifier(UChar32 code_point) {
  return code_point >= 0x1F3FB && code_point <= 0x1F3FF;
}

bool IsEmojiModifierBase(UChar32 code_point) {
  return u_hasBinaryProperty(code_point, UCHAR_EMOJI_MODIFIER_BASE);
}

bool IsEmojiKeycapBase(UChar32 code_point) {
  return (code_point >= '0' && code_point <= '9') || code_point == '#' ||
         code_point == '*';
}

// http://www.unicode.org/reports/tr51/proposed.html#valid-emoji-tag-sequences
bool IsEmojiTagSequence(UChar32 code_point) {
  return (code_point >= 0xE0030 && code_point <= 0xE0039) ||
         (code_point >= 0xE0061 && code_point <= 0xE007A);
}

bool IsVariationSelector(UChar32 code_point) {
  return u_hasBinaryProperty(code_point, UCHAR_VARIATION_SELECTOR);
}

// Returns `\p{Extended_Pictographic}` for UAX#29 [GB11].
// [GB11]: https://unicode.org/reports/tr29/tr29-33.html#GB11
bool IsExtendedPictographicGb11(UChar32 code_point) {
  return u_hasBinaryProperty(code_point, UCHAR_EXTENDED_PICTOGRAPHIC) ||
         u_hasBinaryProperty(code_point, UCHAR_EMOJI);
}

enum class State : uint8_t {
  // Initial state.
  kStart,
  // The current offset is just before line feed.
  kBeforeLF,
  // The current offset is just before keycap.
  kBeforeKeycap,
  // The current offset is just before variation selector and keycap.
  kBeforeVSAndKeycap,
  // The current offset is just before emoji modifier.
  kBeforeEmojiModifier,
  // The current offset is just before variation selector and emoji modifier.
  kBeforeVSAndEmojiModifier,
  // The current offset is just before variation sequence.
  kBeforeVS,
  // The current offset is just before ZWJ emoji.
  kBeforeZWJEmoji,
  // The current offset is just before ZWJ.
  kBeforeZWJ,
  // The current offset is just before variation selector and ZWJ.
  kBeforeVSAndZWJ,
  // There are odd numbered RIS from the beginning.
  kOddNumberedRIS,
  // There are even numbered RIS from the beginning.
  kEvenNumberedRIS,
  // The current offset is just before emoji tag sequence cancel tag.
  kBeforeTagTerm,
  // The current offset is inside an emoji tag sequence.
  kInTagSequence,
  // Nothing before the current offset is deleted too.
  kFinished,
};

// Goes over the code points before the offset, the last one first.
class Backspace {
 public:
  void Feed(UChar32 code_point);
  // A code unit of a surrogate pair without the other one, which is deleted
  // alone.
  void FeedBrokenSurrogate() {
    ++code_units_;
    state_ = State::kFinished;
  }

  bool IsFinished() const { return state_ == State::kFinished; }
  size_t CodeUnits() const { return code_units_; }

 private:
  // What `code_point` is as the last one before the offset.
  static State StateBefore(UChar32 code_point);

  State state_ = State::kStart;
  // The number of code units to be deleted.
  size_t code_units_ = 0;
  // The length of the variation selector that was just seen.
  size_t vs_code_units_ = 0;
  // Whether the base of a tag sequence is on its way, which ends it: no ZWJ
  // sequence goes on before that.
  bool processing_tag_sequence_base_ = false;
};

// static
State Backspace::StateBefore(UChar32 code_point) {
  if (code_point == '\n') {
    return State::kBeforeLF;
  }
  if (IsVariationSelector(code_point)) {
    return State::kBeforeVS;
  }
  if (IsRegionalIndicator(code_point)) {
    return State::kOddNumberedRIS;
  }
  if (IsModifier(code_point)) {
    return State::kBeforeEmojiModifier;
  }
  if (IsExtendedPictographicGb11(code_point)) {
    return State::kBeforeZWJEmoji;
  }
  if (code_point == kCombiningEnclosingKeycap) {
    return State::kBeforeKeycap;
  }
  // Emoji tag sequences end with CANCEL TAG (U+E007F).
  // http://www.unicode.org/reports/tr51/#def_emoji_tag_sequence
  if (code_point == kCancelTag) {
    return State::kBeforeTagTerm;
  }
  return State::kFinished;
}

void Backspace::Feed(UChar32 code_point) {
  const size_t length = U16_LENGTH(code_point);
  // Each way out that goes on sets the next one.
  const State state = state_;
  state_ = State::kFinished;
  switch (state) {
    case State::kStart:
      code_units_ = length;
      state_ = StateBefore(code_point);
      return;
    case State::kBeforeLF:
      if (code_point == '\r') {
        code_units_ += length;
      }
      return;
    case State::kBeforeKeycap:
      if (IsVariationSelector(code_point)) {
        vs_code_units_ = length;
        state_ = State::kBeforeVSAndKeycap;
      } else if (IsEmojiKeycapBase(code_point)) {
        code_units_ += length;
      }
      return;
    case State::kBeforeVSAndKeycap:
      if (IsEmojiKeycapBase(code_point)) {
        code_units_ += vs_code_units_ + length;
      }
      return;
    case State::kBeforeEmojiModifier:
      if (IsVariationSelector(code_point)) {
        vs_code_units_ = length;
        state_ = State::kBeforeVSAndEmojiModifier;
      } else if (IsEmojiModifierBase(code_point)) {
        code_units_ += length;
        if (!processing_tag_sequence_base_) {
          state_ = State::kBeforeZWJEmoji;
        }
      }
      return;
    case State::kBeforeVSAndEmojiModifier:
      if (IsEmojiModifierBase(code_point)) {
        code_units_ += vs_code_units_ + length;
      }
      return;
    case State::kBeforeVS:
      if (IsExtendedPictographicGb11(code_point)) {
        code_units_ += length;
        if (!processing_tag_sequence_base_) {
          state_ = State::kBeforeZWJEmoji;
        }
      } else if (!IsVariationSelector(code_point) &&
                 u_getCombiningClass(code_point) == 0) {
        code_units_ += length;
      }
      return;
    case State::kBeforeZWJEmoji:
      if (code_point == kZeroWidthJoiner) {
        state_ = State::kBeforeZWJ;
      }
      return;
    case State::kBeforeZWJ:
      if (IsExtendedPictographicGb11(code_point)) {
        // +1 for ZWJ.
        code_units_ += length + 1;
        state_ = IsModifier(code_point) ? State::kBeforeEmojiModifier
                                        : State::kBeforeZWJEmoji;
      } else if (IsVariationSelector(code_point)) {
        vs_code_units_ = length;
        state_ = State::kBeforeVSAndZWJ;
      }
      return;
    case State::kBeforeVSAndZWJ:
      if (IsExtendedPictographicGb11(code_point)) {
        // +1 for ZWJ.
        code_units_ += length + 1 + vs_code_units_;
        state_ = State::kBeforeZWJEmoji;
      }
      return;
    case State::kOddNumberedRIS:
      if (IsRegionalIndicator(code_point)) {
        code_units_ += length;
        state_ = State::kEvenNumberedRIS;
      }
      return;
    case State::kEvenNumberedRIS:
      if (IsRegionalIndicator(code_point)) {
        code_units_ -= length;
        state_ = State::kOddNumberedRIS;
      }
      return;
    case State::kBeforeTagTerm:
      // After seeing CANCEL TAG, we expect tag sequence characters.
      // http://www.unicode.org/reports/tr51/#def_emoji_tag_sequence
      if (IsEmojiTagSequence(code_point)) {
        code_units_ += length;
        state_ = State::kInTagSequence;
      }
      return;
    case State::kInTagSequence:
      if (IsEmojiTagSequence(code_point)) {
        code_units_ += length;
        state_ = State::kInTagSequence;
        return;
      }
      // Found the tag_base. Per UTS #51 ED-14a, tag_base can be:
      // - emoji_character
      // - emoji_modifier_sequence
      // - emoji_presentation_sequence
      // https://unicode.org/reports/tr51/#def_emoji_tag_sequence
      if (IsModifier(code_point)) {
        state_ = State::kBeforeEmojiModifier;
      } else if (IsVariationSelector(code_point)) {
        state_ = State::kBeforeVS;
      } else if (!IsExtendedPictographicGb11(code_point)) {
        return;
      }
      code_units_ += length;
      processing_tag_sequence_base_ = true;
      return;
    case State::kFinished:
      break;
  }
  NOTREACHED();
}

}  // namespace

size_t PreviousBackspaceBoundary(std::u16string_view text, size_t offset) {
  DCHECK_GT(offset, 0u);
  DCHECK_LE(offset, text.size());
  Backspace backspace;
  for (size_t index = offset; index > 0 && !backspace.IsFinished();) {
    const char16_t code_unit = text[--index];
    if (!U16_IS_SURROGATE(code_unit)) {
      backspace.Feed(code_unit);
    } else if (U16_IS_TRAIL(code_unit) && index > 0 &&
               U16_IS_LEAD(text[index - 1])) {
      backspace.Feed(U16_GET_SUPPLEMENTARY(text[--index], code_unit));
    } else {
      backspace.FeedBrokenSurrogate();
    }
  }
  return offset - backspace.CodeUnits();
}

}  // namespace mitto::text
