// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_iterator.h

#ifndef MITTO_FONTS_FONT_FALLBACK_ITERATOR_H_
#define MITTO_FONTS_FONT_FALLBACK_ITERATOR_H_

#include <stddef.h>
#include <stdint.h>

#include <set>
#include <utility>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_data_for_range_set.h"
#include "mitto/fonts/font_fallback_priority.h"
#include "mitto/fonts/simple_font_data.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::fonts {

class Font;
class FontCache;
class FontFallbackList;

// Gives the fonts that shaping tries for a run of text, one after the other:
// those of the style's families, the one for the run's emoji, the system's for
// the characters that are left, and at last the first one again, whose missing
// glyph shows for what no font has.
class FontFallbackIterator {
 public:
  using HintCharList = std::vector<UChar32>;

  // `cache` and `font` outlive the iterator.
  FontFallbackIterator(FontCache& cache,
                       const Font& font,
                       FontFallbackPriority font_fallback_priority);

  FontFallbackIterator(const FontFallbackIterator&) = delete;
  FontFallbackIterator& operator=(const FontFallbackIterator&) = delete;

  ~FontFallbackIterator();

  bool HasNext() const { return fallback_stage_ != kOutOfLuck; }

  // Whether the next font is one of the page's faces, for which the hint must
  // have all the characters that are left, and not only one that tells their
  // script.
  bool NeedsHintList() const;

  // Some system fallback APIs need a hint, a character that the font is to
  // have. So do the page's faces that are for some characters alone, of which
  // each that a character needs begins its load. Without a font if there is
  // none left.
  FontDataForRangeSet Next(const HintCharList& hint_list);

  void Reset();

 private:
  enum FallbackStage {
    kFontGroupFonts,
    kSegmentedFace,
    kFallbackPriorityFonts,
    kSystemFonts,
    kFirstCandidateForNotdefGlyph,
    kOutOfLuck
  };

  // The next font of the stage, or of the one after it. Without a font if there
  // is none.
  FontDataForRangeSet NextCandidate(const HintCharList& hint_list);
  // The next font of the style's families, or the next face of the page's.
  FontDataForRangeSet NextOfFamilies(const HintCharList& hint_list);
  bool AlreadyLoadingRangeForHintChar(UChar32 hint_char) const;
  bool RangeSetContributesForHint(const HintCharList& hint_list,
                                  const FontDataForRangeSet& face) const;
  // Whether the font was not given before. It counts as given after this, if
  // it is for every character.
  bool IsUnique(const FontDataForRangeSet& candidate);
  scoped_refptr<const SimpleFontData> UniqueSystemFontForHintList(
      const HintCharList& hint_list);

  const raw_ref<FontCache> cache_;
  const raw_ref<const Font> font_;
  // The font's, whose faces do not change while the iterator is there.
  const raw_ref<FontFallbackList> font_fallback_list_;
  const FontFallbackPriority font_fallback_priority_;
  size_t current_font_data_index_ = 0;
  size_t segmented_face_index_ = 0;
  FallbackStage fallback_stage_ = kFontGroupFonts;
  std::set<UChar32> previously_asked_for_hint_;
  // What makes one of Skia's typefaces another: the face, and whether
  // DirectWrite makes it bolder.
  std::set<std::pair<uint32_t, bool>> unique_fonts_returned_;
  FontDataForRangeSet first_candidate_;
  std::vector<FontDataForRangeSet> tracked_loading_range_sets_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FALLBACK_ITERATOR_H_
