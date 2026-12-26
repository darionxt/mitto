// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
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
// Upstream: third_party/blink/renderer/core/editing/position_units_sentence.cc

#include <stddef.h>

#include <optional>
#include <string_view>

#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/text_iterator.h"
#include "mitto/dom/text_segments.h"
#include "mitto/text/break_iterators.h"
#include "third_party/icu/source/common/unicode/brkiter.h"

namespace mitto {

namespace {

constexpr int kTextBreakDone = icu::BreakIterator::DONE;

TextBoundary Before(size_t offset) {
  return {.offset = offset, .side = CharacterSide::kBefore};
}

TextBoundary After(size_t offset) {
  return {.offset = offset, .side = CharacterSide::kAfter};
}

// The place before the spaces that come before `offset`, which a walk goes past
// between two sentences.
size_t SkipSpacesBackward(std::u16string_view text, size_t offset) {
  while (offset && text[offset - 1] == u' ') {
    --offset;
  }
  return offset;
}

size_t SkipSpacesForward(std::u16string_view text, size_t offset) {
  while (offset < text.size() && text[offset] == u' ') {
    ++offset;
  }
  return offset;
}

std::optional<size_t> SentenceStartBefore(std::u16string_view text,
                                          size_t offset) {
  const int result = text::SentenceBreakIterator(text)->preceding(
      static_cast<int>(SkipSpacesBackward(text, offset)));
  return result == kTextBreakDone ? std::nullopt
                                  : std::optional(static_cast<size_t>(result));
}

std::optional<TextBoundary> FindPreviousSentence(std::u16string_view text,
                                                 size_t offset) {
  const std::optional<size_t> start = SentenceStartBefore(text, offset);
  return start ? std::optional(Before(*start)) : std::nullopt;
}

std::optional<TextBoundary> FindStartOfSentence(std::u16string_view text,
                                                size_t offset) {
  const std::optional<size_t> start = SentenceStartBefore(text, offset);
  if (!start && text.empty()) {
    return std::nullopt;
  }
  // Block boundaries are also sentence boundaries.
  return Before(start.value_or(0));
}

std::optional<TextBoundary> FindEndOfSentence(std::u16string_view text,
                                              size_t offset) {
  const int result = text::SentenceBreakIterator(text)->following(
      static_cast<int>(SkipSpacesForward(text, offset)));
  if (result == kTextBreakDone) {
    if (text.empty()) {
      return std::nullopt;
    }
    // Block boundaries are also sentence boundaries.
    return After(text.size());
  }
  return result == 0 ? Before(0) : After(static_cast<size_t>(result) - 1);
}

bool IsImplicitEndOfSentence(std::u16string_view text, size_t offset) {
  // Example: <p>abc|</p><p>def</p> => <p>abc</p><p>|def</p>
  // foo<div>|<br></div>bar -> foo<div><br></div>|bar
  return offset == text.size() ||
         (offset + 1 == text.size() && text[offset] == u'\n');
}

std::optional<TextBoundary> FindNextSentence(std::u16string_view text,
                                             size_t offset) {
  const int result =
      text::SentenceBreakIterator(text)->following(static_cast<int>(offset));
  if (result == kTextBreakDone) {
    return std::nullopt;
  }
  return result == 0 ? Before(0) : After(static_cast<size_t>(result) - 1);
}

}  // namespace

PositionInFlatTree NextSentencePosition(const PositionInFlatTree& start) {
  if (start.IsNull()) {
    return start;
  }
  bool should_stop_finding = false;
  return AdjustForwardPositionToAvoidCrossingEditingBoundaries(
      FindTextBoundaryForward(start,
                              [&](std::u16string_view text, size_t offset)
                                  -> std::optional<TextBoundary> {
                                if (should_stop_finding) {
                                  return Before(0);
                                }
                                if (IsImplicitEndOfSentence(text, offset)) {
                                  // Since each block is separated by newline ==
                                  // end of sentence code, the finder will stop
                                  // at start of next block rater than between
                                  // blocks.
                                  should_stop_finding = true;
                                  return std::nullopt;
                                }
                                return FindNextSentence(text, offset);
                              }),
      start);
}

PositionInFlatTree PreviousSentencePosition(const PositionInFlatTree& start) {
  if (start.IsNull()) {
    return start;
  }
  return AdjustBackwardPositionToAvoidCrossingEditingBoundaries(
      FindTextBoundaryBackward(start, FindPreviousSentence), start);
}

PositionInFlatTree StartOfSentencePosition(const PositionInFlatTree& position) {
  if (position.IsNull()) {
    return position;
  }
  return AdjustBackwardPositionToAvoidCrossingEditingBoundaries(
      FindTextBoundaryBackward(position, FindStartOfSentence), position);
}

PositionInFlatTree EndOfSentence(const PositionInFlatTree& position) {
  if (position.IsNull()) {
    return position;
  }
  return AdjustForwardPositionToAvoidCrossingEditingBoundaries(
      FindTextBoundaryForward(position, FindEndOfSentence), position);
}

}  // namespace mitto
