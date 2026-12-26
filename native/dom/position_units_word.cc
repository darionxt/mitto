// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006 George Staikos <staikos@kde.org>
// Copyright (C) 2006, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2007-2009 Torch Mobile, Inc.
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
// Upstream: third_party/blink/renderer/core/editing/position_units_word.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.h
// Upstream: third_party/blink/renderer/platform/wtf/text/unicode.h

#include <stddef.h>

#include <optional>
#include <string_view>

#include "base/check_op.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/text_iterator.h"
#include "mitto/dom/text_segments.h"
#include "mitto/text/break_iterators.h"
#include "third_party/icu/source/common/unicode/brkiter.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto {

namespace {

constexpr int kTextBreakDone = icu::BreakIterator::DONE;

TextBoundary Before(size_t offset) {
  return {.offset = offset, .side = CharacterSide::kBefore};
}

TextBoundary After(size_t offset) {
  return {.offset = offset, .side = CharacterSide::kAfter};
}

// The code unit at `offset`, or 0 past either end, as Blink's String gives.
char16_t CodeUnitAt(std::u16string_view text, int offset) {
  const size_t index = static_cast<size_t>(offset);
  return offset >= 0 && index < text.size() ? text[index] : u'\0';
}

bool IsWhitespace(char16_t c) {
  return c == u'\u00A0' || c == u' ' || c == u'\n' || c == u'\t';
}

// Helpers used during word movement
bool IsLineBreak(char16_t c) {
  return c == u'\n' || c == u'\r';
}

bool IsWordBreak(char16_t c) {
  return (u_isprint(c) && !IsWhitespace(c)) || U16_IS_SURROGATE(c) ||
         IsLineBreak(c) || c == u'_';
}

bool IsSymbol(char16_t c) {
  return U_GET_GC_MASK(c) &
         (U_GC_SM_MASK | U_GC_SC_MASK | U_GC_SK_MASK | U_GC_SO_MASK);
}

bool IsWordBoundary(char16_t c) {
  return u_ispunct(c) || IsSymbol(c) || U16_IS_SURROGATE(c);
}

// On Windows next word should skip trailing whitespaces but not line break
TextBoundary SkipWhitespace(std::u16string_view text, int offset) {
  DCHECK_NE(offset, kTextBreakDone);
  for (size_t runner = static_cast<size_t>(offset); runner < text.size();
       ++runner) {
    const char16_t c = text[runner];
    if (IsLineBreak(c) ||
        !(IsWhitespace(c) || u_charDirection(c) == U_WHITE_SPACE_NEUTRAL)) {
      return Before(runner);
    }
  }
  return Before(static_cast<size_t>(offset));
}

std::optional<TextBoundary> FindNextWord(std::u16string_view text,
                                         size_t offset,
                                         bool is_first_text) {
  if (!is_first_text && offset < text.size()) {
    // These conditions check if we found a valid word break position after
    // another iteration of scanning contents from the position that was
    // passed to this function. Ex: |Hello |World|\n |foo |bar
    // When we are after World|, the first call will return no position as there
    // aren't any meaningful word in that text. The next one gets the word |foo,
    // so we return the current position as we don't want to skip this valid
    // position by advancing from this position and return |bar instead.
    if (IsWordBreak(text[offset])) {
      return SkipWhitespace(text, static_cast<int>(offset));
    }
  }
  if (offset == text.size()) {
    return std::nullopt;
  }
  icu::BreakIterator* const it = text::WordBreakIterator(text);
  // The end of the punctuation that follows whitespace, which Windows stops at:
  // "word ..." stops at "...", while "word.more" does not at ".".
  std::optional<int> punctuation_after_space;
  for (int runner = it->following(static_cast<int>(offset));
       runner != kTextBreakDone; runner = it->following(runner)) {
    const char16_t before = CodeUnitAt(text, runner - 1);
    const char16_t after = CodeUnitAt(text, runner);
    const bool is_in_text = static_cast<size_t>(runner) < text.size();
    // Move after line break
    if (IsLineBreak(after)) {
      // Return accumulated punctuation boundary if it was preceded by
      // whitespace, even if immediately followed by a line break.
      return SkipWhitespace(text, punctuation_after_space.value_or(runner));
    }
    // Accumulate punctuation/surrogate pair runs.
    if (is_in_text && IsWordBoundary(after)) {
      if (u_isalnum(before)) {
        return SkipWhitespace(text, runner);
      }
      if (!punctuation_after_space && IsWhitespace(before)) {
        punctuation_after_space = runner;
      }
      continue;
    }
    // Return accumulated punctuation boundary if it was preceded by whitespace.
    // This fixes asymmetric word navigation where forward/backward movement
    // would stop at different positions for patterns like "word ..." or
    // "word !!!"
    if (punctuation_after_space) {
      return SkipWhitespace(text, *punctuation_after_space);
    }
    // We stop searching in the following conditions:
    // 1. When the character preceding the break is
    //    alphanumeric or punctuations or underscore or linebreaks.
    // 2. When the character preceding the break is a whitespace and
    //    the character following it is an alphanumeric or punctuations
    //    or underscore or linebreaks.
    if (is_in_text &&
        (IsWordBreak(before) || (IsWhitespace(before) && IsWordBreak(after)))) {
      return SkipWhitespace(text, runner);
    }
  }
  if (text.back() != u'\n') {
    return After(text.size() - 1);
  }
  return std::nullopt;
}

std::optional<TextBoundary> FindPreviousWord(std::u16string_view text,
                                             size_t offset,
                                             bool is_first_text) {
  if (!is_first_text && offset > 0) {
    // As in FindNextWord(), with |Hello |World|\n |foo |bar from before |foo,
    // where the word World| of the next text is where to stop.
    if (IsWordBreak(text[offset - 1])) {
      return Before(offset);
    }
  }
  if (!offset || text.empty()) {
    return std::nullopt;
  }
  icu::BreakIterator* const it = text::WordBreakIterator(text);
  std::optional<int> punctuation;
  for (int runner = it->preceding(static_cast<int>(offset));
       runner != kTextBreakDone; runner = it->preceding(runner)) {
    const char16_t after = CodeUnitAt(text, runner);
    // Accumulate punctuation/surrogate pair runs.
    if (IsWordBoundary(after)) {
      if (u_isalnum(CodeUnitAt(text, runner - 1))) {
        return Before(static_cast<size_t>(runner));
      }
      punctuation = runner;
      continue;
    }

    if (punctuation) {
      return Before(static_cast<size_t>(*punctuation));
    }
    // We stop searching when the character following the break is
    // alphanumeric or punctuations or underscore or linebreaks.
    if (IsWordBreak(after)) {
      return Before(static_cast<size_t>(runner));
    }
  }
  return Before(0);
}

std::optional<TextBoundary> FindEndOfWord(std::u16string_view text,
                                          size_t offset,
                                          bool is_first_text) {
  if (is_first_text && offset == text.size()) {
    return After(offset);
  }
  const int result =
      text::WordBreakIterator(text)->following(static_cast<int>(offset));
  if (result == kTextBreakDone || result == 0) {
    return std::nullopt;
  }
  return After(static_cast<size_t>(result) - 1);
}

std::optional<TextBoundary> FindStartOfWord(std::u16string_view text,
                                            size_t offset,
                                            bool is_first_text) {
  if (is_first_text) {
    if (offset == text.size()) {
      return After(text.size());
    }
    ++offset;
  }
  const int result =
      text::WordBreakIterator(text)->preceding(static_cast<int>(offset));
  if (result == kTextBreakDone) {
    return std::nullopt;
  }
  return Before(static_cast<size_t>(result));
}

// The two where a place between two words is in the first.

std::optional<TextBoundary> FindEndOfPreviousWord(std::u16string_view text,
                                                  size_t offset,
                                                  bool is_first_text) {
  if (is_first_text) {
    if (!offset) {
      return Before(0);
    }
    --offset;
  }
  return FindEndOfWord(text, offset, /*is_first_text=*/false);
}

std::optional<TextBoundary> FindStartOfPreviousWord(std::u16string_view text,
                                                    size_t offset,
                                                    bool is_first_text) {
  if (is_first_text && !offset) {
    return Before(0);
  }
  return FindStartOfWord(text, offset, /*is_first_text=*/false);
}

using WordFinder = std::optional<TextBoundary> (*)(std::u16string_view text,
                                                   size_t offset,
                                                   bool is_first_text);

PositionInFlatTree FindForward(const PositionInFlatTree& start,
                               WordFinder find) {
  if (start.IsNull()) {
    return PositionInFlatTree();
  }
  bool is_first_text = true;
  return AdjustForwardPositionToAvoidCrossingEditingBoundaries(
      FindTextBoundaryForward(start,
                              [&](std::u16string_view text, size_t offset) {
                                const bool is_first = is_first_text;
                                is_first_text = false;
                                return find(text, offset, is_first);
                              }),
      start);
}

PositionInFlatTree FindBackward(const PositionInFlatTree& start,
                                WordFinder find) {
  if (start.IsNull()) {
    return PositionInFlatTree();
  }
  bool is_first_text = true;
  return AdjustBackwardPositionToAvoidCrossingEditingBoundaries(
      FindTextBoundaryBackward(start,
                               [&](std::u16string_view text, size_t offset) {
                                 const bool is_first = is_first_text;
                                 is_first_text = false;
                                 return find(text, offset, is_first);
                               }),
      start);
}

}  // namespace

PositionInFlatTree NextWordPosition(const PositionInFlatTree& start) {
  return FindForward(start, FindNextWord);
}

PositionInFlatTree PreviousWordPosition(const PositionInFlatTree& start) {
  return FindBackward(start, FindPreviousWord);
}

PositionInFlatTree StartOfWordPosition(const PositionInFlatTree& position,
                                       WordSide side) {
  return FindBackward(position, side == WordSide::kNextWordIfOnBoundary
                                    ? FindStartOfWord
                                    : FindStartOfPreviousWord);
}

PositionInFlatTree EndOfWordPosition(const PositionInFlatTree& position,
                                     WordSide side) {
  return FindForward(position, side == WordSide::kNextWordIfOnBoundary
                                   ? FindEndOfWord
                                   : FindEndOfPreviousWord);
}

}  // namespace mitto
