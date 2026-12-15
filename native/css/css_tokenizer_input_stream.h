// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The input of the CSS tokenizer, which it reads a few code units ahead.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_tokenizer_input_stream.h
// Upstream: third_party/blink/renderer/core/css/parser/css_tokenizer_input_stream.cc

#ifndef MITTO_CSS_CSS_TOKENIZER_INPUT_STREAM_H_
#define MITTO_CSS_CSS_TOKENIZER_INPUT_STREAM_H_

#include <stddef.h>

#include <algorithm>
#include <string_view>

#include "mitto/css/css_parser_idioms.h"

namespace mitto {

// What the stream gives at its end, and also for a U+0000 that only
// PeekWithoutReplacement() sees, as in Blink.
inline constexpr char16_t kCssEndOfFileMarker = 0;

class CssTokenizerInputStream {
 public:
  explicit CssTokenizerInputStream(std::u16string_view input) : input_(input) {}

  // The next code unit, with U+0000 and a lone surrogate replaced, or
  // kCssEndOfFileMarker at the end.
  char16_t NextInputChar() const {
    if (offset_ >= input_.size()) {
      return kCssEndOfFileMarker;
    }
    const char16_t result = input_[offset_];
    if (!result ||
        (IsLeadingSurrogate(result) &&
         !IsTrailingSurrogate(PeekWithoutReplacement(1))) ||
        (IsTrailingSurrogate(result) &&
         !IsLeadingSurrogate(PeekPreviousCharWithoutReplacement()))) {
      return static_cast<char16_t>(kCssReplacementCharacter);
    }
    return result;
  }

  char16_t PeekPreviousCharWithoutReplacement() const {
    return offset_ == 0 ? kCssEndOfFileMarker : input_[offset_ - 1];
  }

  // The code unit `lookahead` after the next, or kCssEndOfFileMarker past the
  // end, which a U+0000 of the input also gives.
  char16_t PeekWithoutReplacement(size_t lookahead) const {
    if (lookahead >= input_.size() - offset_) {
      return kCssEndOfFileMarker;
    }
    return input_[offset_ + lookahead];
  }

  void Advance(size_t count = 1) {
    offset_ = std::min(offset_ + count, input_.size());
  }

  void PushBack() { --offset_; }

  template <bool Predicate(char32_t)>
  size_t SkipWhilePredicate(size_t lookahead) const {
    while (offset_ + lookahead < input_.size() &&
           Predicate(input_[offset_ + lookahead])) {
      ++lookahead;
    }
    return lookahead;
  }

  void AdvanceUntilNonWhitespace() {
    offset_ += SkipWhilePredicate<IsHtmlSpace>(0);
  }

  // The number in the next `length` code units, which the tokenizer has found
  // to be one.
  double GetDouble(size_t length) const;

  std::u16string_view Range(size_t start, size_t length) const {
    return input_.substr(start, length);
  }

  std::u16string_view RangeFrom(size_t start) const {
    return input_.substr(std::min(start, input_.size()));
  }

  size_t Offset() const { return offset_; }
  void Restore(size_t offset) { offset_ = std::min(offset, input_.size()); }
  bool AtEnd() const { return offset_ >= input_.size(); }

 private:
  const std::u16string_view input_;
  size_t offset_ = 0;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_TOKENIZER_INPUT_STREAM_H_
