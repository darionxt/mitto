// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/text/justification_opportunity.cc

#include "mitto/fonts/justification_context.h"

#include <stddef.h>

#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/character.h"
#include "mitto/text/character_break_iterator.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::fonts {

namespace {

constexpr UChar32 kObjectReplacementCharacter = 0xFFFC;

UChar32 CodePointAt(std::u16string_view text, int offset) {
  UChar32 character = 0;
  U16_GET(text, 0, offset, base::checked_cast<int>(text.size()), character);
  return character;
}

}  // namespace

std::pair<bool, bool> JustificationContext::CheckOpportunity(
    text::TextJustify method,
    UChar32 character) {
  if (IsDefaultIgnorable(character)) {
    return {false, false};
  }
  Type type = Type::kNormal;
  if (character == kObjectReplacementCharacter) {
    type = Type::kAtomicInline;
  } else if (IsCursiveScript(character)) {
    type = Type::kCursive;
  }
  const Type previous_type = std::exchange(previous_type_, type);

  switch (method) {
    // https://drafts.csswg.org/css-text-4/#valdef-text-justify-none
    case text::TextJustify::kNone:
      is_after_opportunity_ = false;
      return {false, false};

    // https://drafts.csswg.org/css-text-4/#valdef-text-justify-inter-character
    case text::TextJustify::kInterCharacter: {
      if (type != Type::kNormal) {
        // For atomic inlines and cursive scripts, we should expand before
        // the glyph if the previous character type is different from the
        // current one.
        const bool expand_before =
            !is_after_opportunity_ && previous_type != type;
        // We never expand after an atomic inline or a cursive script because
        // the next character might have the same type.
        is_after_opportunity_ = false;
        return {expand_before, false};
      }
      // We should expand before this glyph if the glyph is placed after an
      // atomic inline or a cursive script.
      const bool expand_before = !is_after_opportunity_;
      is_after_opportunity_ = true;
      return {expand_before, true};
    }

    // https://drafts.csswg.org/css-text-4/#valdef-text-justify-inter-word
    case text::TextJustify::kInterWord:
      is_after_opportunity_ = TreatAsSpace(character);
      return {false, is_after_opportunity_};

    // https://drafts.csswg.org/css-text-4/#valdef-text-justify-auto
    case text::TextJustify::kAuto:
      // See below.
      break;
  }

  if (TreatAsSpace(character)) {
    is_after_opportunity_ = true;
    return {false, true};
  }

  // IsCjkIdeographOrSymbol() has opportunities both before and after
  // each character.
  // http://www.w3.org/TR/jlreq/#line_adjustment
  if (!IsCjkIdeographOrSymbol(character)) {
    is_after_opportunity_ = false;
    return {false, false};
  }

  // We won't expand before this character if
  //  - We expand after the previous character, or
  //  - The character is at the beginning of a text.
  const bool expand_before = !is_after_opportunity_;
  is_after_opportunity_ = true;
  return {expand_before, true};
}

uint32_t JustificationContext::CountOpportunity(text::TextJustify method,
                                                UChar32 character) {
  const auto [before, after] = CheckOpportunity(method, character);
  return (before ? 1 : 0) + (after ? 1 : 0);
}

uint32_t JustificationContext::CountOpportunities(
    text::TextJustify method,
    std::u16string_view text,
    text::TextDirection direction) {
  uint32_t count = 0;
  if (text.empty()) {
    return count;
  }
  const int length = base::checked_cast<int>(text.size());
  text::CharacterBreakIterator iterator(text);
  if (IsLtr(direction)) {
    for (int i = 0; i != text::kTextBreakDone && i < length;
         i = iterator.Next()) {
      count += CountOpportunity(method, CodePointAt(text, i));
    }
  } else {
    for (int i = iterator.Preceding(length); i != text::kTextBreakDone;
         i = iterator.Preceding(i)) {
      count += CountOpportunity(method, CodePointAt(text, i));
    }
  }
  return count;
}

}  // namespace mitto::fonts
