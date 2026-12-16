// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_priority.h

#ifndef MITTO_FONTS_FONT_FALLBACK_PRIORITY_H_
#define MITTO_FONTS_FONT_FALLBACK_PRIORITY_H_

namespace mitto::fonts {

// How a run of text shows its emoji: as text, or in text or emoji style, which
// a variation selector may ask for.
enum class FontFallbackPriority {
  kText,
  kEmojiText,
  kEmojiTextWithVS,
  kEmojiEmoji,
  kEmojiEmojiWithVS,
};

inline bool IsEmojiPresentationEmoji(FontFallbackPriority priority) {
  return priority == FontFallbackPriority::kEmojiEmoji ||
         priority == FontFallbackPriority::kEmojiEmojiWithVS;
}

inline bool IsTextPresentationEmoji(FontFallbackPriority priority) {
  return priority == FontFallbackPriority::kEmojiText ||
         priority == FontFallbackPriority::kEmojiTextWithVS;
}

inline bool IsNonTextFallbackPriority(FontFallbackPriority priority) {
  return IsEmojiPresentationEmoji(priority) ||
         IsTextPresentationEmoji(priority);
}

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FALLBACK_PRIORITY_H_
