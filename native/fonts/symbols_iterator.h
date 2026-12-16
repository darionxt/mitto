// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/symbols_iterator.h
// Upstream: third_party/blink/renderer/platform/fonts/utf16_ragel_iterator.h
// Upstream: third_party/blink/renderer/platform/text/emoji_segmentation_category.h

#ifndef MITTO_FONTS_SYMBOLS_ITERATOR_H_
#define MITTO_FONTS_SYMBOLS_ITERATOR_H_

#include <stdint.h>

#include <string_view>

#include "base/check_op.h"
#include "mitto/fonts/font_fallback_priority.h"

namespace mitto::fonts {

// Must match the categories defined in
// `third-party/emoji-segmenter/src/emoji_presentation_scanner.rl`.
enum class EmojiSegmentationCategory : uint8_t {
  kEmoji = 0,
  kEmojiTextPresentation = 1,
  kEmojiEmojiPresentation = 2,
  kEmojiModifierBase = 3,
  kEmojiModifier = 4,
  kEmojiVsBase = 5,
  kRegionalIndicator = 6,
  kKeycapBase = 7,
  kCombiningEnclosingKeycap = 8,
  kCombiningEnclosingCircleBackslash = 9,
  kZwj = 10,
  kVs15 = 11,
  kVs16 = 12,
  kTagBase = 13,
  kTagSequence = 14,
  kTagTerm = 15,

  kMaxCategory = 16,
  kInvalidCacheEntry = 17
};

// These operators are needed for the generated code at
// `third_party/emoji-segmenter`.
inline bool operator<(EmojiSegmentationCategory a, uint8_t b) {
  return static_cast<uint8_t>(a) < b;
}
inline bool operator>(EmojiSegmentationCategory a, uint8_t b) {
  return static_cast<uint8_t>(a) > b;
}
inline bool operator<=(EmojiSegmentationCategory a, uint8_t b) {
  return static_cast<uint8_t>(a) <= b;
}
inline bool operator<=(uint8_t a, EmojiSegmentationCategory b) {
  return a <= static_cast<uint8_t>(b);
}
inline uint8_t operator-(EmojiSegmentationCategory a, uint8_t b) {
  return static_cast<uint8_t>(a) - b;
}

// UTF16RagelIterator is set up on top of UTF-16 text and as such is used as an
// adapter between it and the Ragel-based emoji scanner. It supports forwarding
// and reversing using arithmetic operators. Dereferencing the iterator means
// retrieving a character class as defined in the Ragel grammar of
// third-party/emoji-segmenter. The dereferenced character category is cached
// since Ragel dereferences multiple times without moving the iterator's cursor.
class UTF16RagelIterator {
 public:
  UTF16RagelIterator() = default;

  // `buffer` outlives the iterator.
  explicit UTF16RagelIterator(std::u16string_view buffer) : buffer_(buffer) {}

  UTF16RagelIterator end() const {
    UTF16RagelIterator end = *this;
    end.cursor_ = size();
    return end;
  }

  uint32_t size() const { return static_cast<uint32_t>(buffer_.size()); }

  uint32_t Cursor() const { return cursor_; }
  void SetCursor(uint32_t cursor) {
    DCHECK_LT(cursor, size());
    cursor_ = cursor;
    InvalidateCache();
  }

  UTF16RagelIterator& operator+=(int count);
  UTF16RagelIterator operator+(int count) const {
    UTF16RagelIterator result = *this;
    return result += count;
  }
  UTF16RagelIterator operator-(int count) const { return *this + -count; }
  int operator-(const UTF16RagelIterator& other) const {
    return static_cast<int>(cursor_) - static_cast<int>(other.cursor_);
  }

  UTF16RagelIterator& operator++() { return *this += 1; }
  UTF16RagelIterator& operator--() { return *this += -1; }
  UTF16RagelIterator operator++(int) {
    const UTF16RagelIterator result = *this;
    ++*this;
    return result;
  }
  UTF16RagelIterator operator--(int) {
    const UTF16RagelIterator result = *this;
    --*this;
    return result;
  }

  // We need this integer assignment operator because Ragel has initialization
  // code for assigning 0 to ts, te, which keeps them as they are.
  UTF16RagelIterator operator=(int value) {
    DCHECK_EQ(value, 0);
    UTF16RagelIterator result = *this;
    result.cursor_ = 0;
    return result;
  }

  EmojiSegmentationCategory operator*();

  bool operator==(const UTF16RagelIterator& other) const {
    return buffer_.data() == other.buffer_.data() &&
           buffer_.size() == other.buffer_.size() && cursor_ == other.cursor_;
  }

  // Peeks the codepoint after the cursor's. Note: Does not peek the
  // `EmojiSegmentationCategory` as does `operator*()`. For performance reasons,
  // this method is simplified to return U+FFFD when the cursor is at the end of
  // the stream, instead of using `std::optional` or similar.
  int32_t PeekCodepoint() const;

 private:
  void InvalidateCache() {
    cached_category_ = EmojiSegmentationCategory::kInvalidCacheEntry;
  }

  std::u16string_view buffer_;
  uint32_t cursor_ = 0;
  EmojiSegmentationCategory cached_category_ =
      EmojiSegmentationCategory::kInvalidCacheEntry;
};

// SymbolsIterator is used to segment text based on emoji presentations (text or
// emoji) and emoji variation selectors (U+FE0E and U+FE0F) presence. All
// characters in each of the returned segments should represent only one of 4
// scenarios:
//
// 1) All characters in the segment are emoji characters in emoji presentation
// without emoji variation selectors (vs).
//
// 2) All characters in the segment are pairs of emoji base character +
// variation selector 16 (U+FE0F).
//
// 3) All characters in the segment are text characters, including emoji
// characters in text presentation without variation selector 15. This includes
// pairs of non emoji base character + variation selector 15.
//
// 4) All characters in the segment are pairs of emoji base character +
// variation selector 15 (U+FE0E).
class SymbolsIterator {
 public:
  // `buffer` outlives the iterator.
  explicit SymbolsIterator(std::u16string_view buffer);

  SymbolsIterator(const SymbolsIterator&) = delete;
  SymbolsIterator& operator=(const SymbolsIterator&) = delete;

  // Gives where the next segment ends, and its kind. False at the text's end.
  bool Consume(uint32_t* symbols_limit, FontFallbackPriority* priority);

 private:
  void ScanToken();

  UTF16RagelIterator buffer_iterator_;
  uint32_t cursor_ = 0;

  uint32_t next_token_end_ = 0;
  bool next_token_emoji_ = false;
  bool next_token_has_vs_ = false;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_SYMBOLS_ITERATOR_H_
