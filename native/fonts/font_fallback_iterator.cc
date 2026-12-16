// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_iterator.cc

#include "mitto/fonts/font_fallback_iterator.h"

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_fallback_win.h"

namespace mitto::fonts {

namespace {

size_t ChooseHintIndex(const FontFallbackIterator::HintCharList& hint_list) {
  // crbug.com/618178 has a test case where no Myanmar font is ever found,
  // because the run starts with a punctuation character with a script value of
  // common. Our current font fallback code does not find a very meaningful
  // result for this.
  // So if we have multiple hint characters (which indicates that a
  // multi-character grapheme or more failed to shape, then we can try to be
  // smarter and select the first character that has an actual script value.
  DCHECK(!hint_list.empty());
  for (size_t i = 1; i < hint_list.size(); ++i) {
    if (HasLikelyScript(hint_list[i])) {
      return i;
    }
  }
  return 0;
}

}  // namespace

FontFallbackIterator::FontFallbackIterator(
    FontCache& cache,
    const Font& font,
    FontFallbackPriority font_fallback_priority)
    : cache_(cache),
      font_(font),
      font_fallback_priority_(font_fallback_priority) {}

FontFallbackIterator::~FontFallbackIterator() = default;

void FontFallbackIterator::Reset() {
  current_font_data_index_ = 0;
  fallback_stage_ = kFontGroupFonts;
  previously_asked_for_hint_.clear();
  unique_fonts_returned_.clear();
  first_candidate_ = nullptr;
}

bool FontFallbackIterator::IsUnique(const SimpleFontData& candidate) {
  const FontKey& key = candidate.platform_data().key();
  return unique_fonts_returned_.emplace(key.face, key.made_up_bold).second;
}

// Blink calls itself for the next font. A loop takes no stack for each of the
// families that name a font again.
scoped_refptr<const SimpleFontData> FontFallbackIterator::Next(
    const HintCharList& hint_list) {
  while (fallback_stage_ != kFirstCandidateForNotdefGlyph &&
         fallback_stage_ != kOutOfLuck) {
    scoped_refptr<const SimpleFontData> candidate = NextCandidate(hint_list);
    if (!candidate || !IsUnique(*candidate)) {
      continue;
    }
    // Save first candidate to be returned if all other fonts fail, and we need
    // it to render the .notdef glyph.
    if (!first_candidate_) {
      first_candidate_ = candidate;
    }
    return candidate;
  }
  if (fallback_stage_ == kOutOfLuck) {
    return nullptr;
  }
  fallback_stage_ = kOutOfLuck;
  CHECK(first_candidate_);
  return first_candidate_;
}

scoped_refptr<const SimpleFontData> FontFallbackIterator::NextCandidate(
    const HintCharList& hint_list) {
  switch (fallback_stage_) {
    case kFontGroupFonts:
      if (current_font_data_index_ < font_->fonts().size()) {
        return font_->fonts()[current_font_data_index_++];
      }
      // We are now looking at system fonts, either for prioritized symbol or
      // emoji fonts or by calling system fallback API.
      fallback_stage_ = IsNonTextFallbackPriority(font_fallback_priority_)
                            ? kFallbackPriorityFonts
                            : kSystemFonts;
      return nullptr;

    case kFallbackPriorityFonts:
      // Only try one fallback priority font,
      // then proceed to regular system fallback.
      fallback_stage_ = kSystemFonts;
      return cache_->FallbackFontForCharacter(
          font_->description(), static_cast<uint32_t>(hint_list.front()),
          font_fallback_priority_);

    case kSystemFonts:
      // We've reached pref + system fallback.
      if (auto system_font = UniqueSystemFontForHintList(hint_list)) {
        return system_font;
      }
      // If we don't have options from the system fallback anymore or had
      // previously returned them, we only have the last resort font left.
      fallback_stage_ = kFirstCandidateForNotdefGlyph;
      return cache_->GetLastResortFallbackFont(font_->description());

    case kFirstCandidateForNotdefGlyph:
    case kOutOfLuck:
      break;
  }
  NOTREACHED();
}

scoped_refptr<const SimpleFontData>
FontFallbackIterator::UniqueSystemFontForHintList(
    const HintCharList& hint_list) {
  // When we're asked for a fallback for the same characters again, we give up
  // because the shaper must have previously tried shaping with the font
  // already.
  if (hint_list.empty()) {
    return nullptr;
  }
  const UChar32 hint = hint_list[ChooseHintIndex(hint_list)];
  if (!hint || !previously_asked_for_hint_.insert(hint).second) {
    return nullptr;
  }
  return cache_->FallbackFontForCharacter(font_->description(),
                                          static_cast<uint32_t>(hint),
                                          FontFallbackPriority::kText);
}

}  // namespace mitto::fonts
