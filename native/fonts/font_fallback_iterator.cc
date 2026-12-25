// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_iterator.cc

#include "mitto/fonts/font_fallback_iterator.h"

#include <algorithm>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/fonts/character.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_fallback_list.h"
#include "mitto/fonts/font_fallback_win.h"
#include "mitto/fonts/segmented_font_data.h"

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
      font_fallback_list_(font.EnsureFontFallbackList()),
      font_fallback_priority_(font_fallback_priority) {}

FontFallbackIterator::~FontFallbackIterator() = default;

void FontFallbackIterator::Reset() {
  current_font_data_index_ = 0;
  segmented_face_index_ = 0;
  fallback_stage_ = kFontGroupFonts;
  previously_asked_for_hint_.clear();
  unique_fonts_returned_.clear();
  first_candidate_ = {};
  tracked_loading_range_sets_.clear();
}

bool FontFallbackIterator::AlreadyLoadingRangeForHintChar(
    UChar32 hint_char) const {
  return std::ranges::any_of(
      tracked_loading_range_sets_, [hint_char](const auto& face) {
        return face.Contains(static_cast<uint32_t>(hint_char));
      });
}

bool FontFallbackIterator::RangeSetContributesForHint(
    const HintCharList& hint_list,
    const FontDataForRangeSet& face) const {
  return std::ranges::any_of(hint_list, [&](UChar32 hint) {
    // If it's a pending custom font, we need to make sure it can render any
    // new characters, otherwise we may trigger a redundant load. In other
    // cases (already loaded or not a custom font), we can use it right away.
    // Loading data url fonts doesn't incur extra network cost, so we always
    // load them.
    return face.Contains(static_cast<uint32_t>(hint)) &&
           (!face.IsPendingCustomFont() || face.IsPendingDataUrlCustomFont() ||
            !AlreadyLoadingRangeForHintChar(hint));
  });
}

bool FontFallbackIterator::IsUnique(const FontDataForRangeSet& candidate) {
  const FontKey& key = candidate.font_data->platform_data().key();
  const std::pair<uint32_t, bool> typeface(key.face, key.made_up_bold);
  // We don't want to skip subsetted ranges because HarfBuzzShaper's behavior
  // depends on the subsetting.
  return candidate.IsEntireRange()
             ? unique_fonts_returned_.insert(typeface).second
             : !unique_fonts_returned_.contains(typeface);
}

bool FontFallbackIterator::NeedsHintList() const {
  if (fallback_stage_ == kSegmentedFace) {
    return true;
  }
  if (fallback_stage_ != kFontGroupFonts) {
    return false;
  }
  const FontData* const font_data =
      font_fallback_list_->FontDataAt(current_font_data_index_);
  return font_data && font_data->AsSegmented();
}

// Blink calls itself for the next font. A loop takes no stack for each of the
// families that name a font again.
FontDataForRangeSet FontFallbackIterator::Next(const HintCharList& hint_list) {
  while (fallback_stage_ != kFirstCandidateForNotdefGlyph &&
         fallback_stage_ != kOutOfLuck) {
    FontDataForRangeSet candidate = NextCandidate(hint_list);
    if (!candidate.font_data || !IsUnique(candidate)) {
      continue;
    }
    // Save first candidate to be returned if all other fonts fail, and we need
    // it to render the .notdef glyph.
    if (!first_candidate_.font_data) {
      first_candidate_ = candidate;
    }
    return candidate;
  }
  if (fallback_stage_ == kOutOfLuck) {
    return {};
  }
  fallback_stage_ = kOutOfLuck;
  CHECK(first_candidate_.font_data);
  return first_candidate_;
}

FontDataForRangeSet FontFallbackIterator::NextCandidate(
    const HintCharList& hint_list) {
  switch (fallback_stage_) {
    case kFontGroupFonts:
    case kSegmentedFace:
      return NextOfFamilies(hint_list);

    case kFallbackPriorityFonts:
      // Only try one fallback priority font,
      // then proceed to regular system fallback.
      fallback_stage_ = kSystemFonts;
      return {.font_data = cache_->FallbackFontForCharacter(
                  font_->description(),
                  static_cast<uint32_t>(hint_list.front()),
                  font_fallback_priority_)};

    case kSystemFonts:
      // We've reached pref + system fallback.
      if (auto system_font = UniqueSystemFontForHintList(hint_list)) {
        return {.font_data = std::move(system_font)};
      }
      // If we don't have options from the system fallback anymore or had
      // previously returned them, we only have the last resort font left.
      fallback_stage_ = kFirstCandidateForNotdefGlyph;
      return {.font_data =
                  cache_->GetLastResortFallbackFont(font_->description())};

    case kFirstCandidateForNotdefGlyph:
    case kOutOfLuck:
      break;
  }
  NOTREACHED();
}

FontDataForRangeSet FontFallbackIterator::NextOfFamilies(
    const HintCharList& hint_list) {
  const FontData* const font_data =
      font_fallback_list_->FontDataAt(current_font_data_index_);
  if (!font_data) {
    // If there is no fontData coming from the fallback list, it means
    // we are now looking at system fonts, either for prioritized symbol
    // or emoji fonts or by calling system fallback API.
    fallback_stage_ = IsNonTextFallbackPriority(font_fallback_priority_)
                          ? kFallbackPriorityFonts
                          : kSystemFonts;
    return {};
  }

  // Otherwise we've received a fontData from the font-family: set of fonts,
  // and a non-segmented one in this case.
  const SegmentedFontData* const segmented = font_data->AsSegmented();
  if (!segmented) {
    // Skip forward to the next font family for the next call to next().
    ++current_font_data_index_;
    if (font_data->IsLoading()) {
      return {};
    }
    // Such a font is the same for every character.
    return {.font_data =
                base::WrapRefCounted(&font_data->FontDataForCharacter(kSpace))};
  }

  // Iterate over ranges of a segmented font below.
  if (fallback_stage_ != kSegmentedFace) {
    segmented_face_index_ = 0;
    fallback_stage_ = kSegmentedFace;
  }
  const FontDataForRangeSet& face = segmented->FaceAt(segmented_face_index_);
  ++segmented_face_index_;
  if (segmented_face_index_ == segmented->NumFaces()) {
    // Switch from iterating over a segmented face to the next family from
    // the font-family: group of fonts.
    fallback_stage_ = kFontGroupFonts;
    ++current_font_data_index_;
  }

  if (!RangeSetContributesForHint(hint_list, face)) {
    return {};
  }
  font_fallback_list_->BeginLoadIfNeeded(*face.font_data);
  if (!face.font_data->IsLoading()) {
    return face;
  }
  tracked_loading_range_sets_.push_back(face);
  return {};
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
