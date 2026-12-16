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
#include "mitto/fonts/font_fallback_priority.h"
#include "mitto/fonts/simple_font_data.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::fonts {

class Font;
class FontCache;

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

  // Some system fallback APIs need a hint, a character that the font is to
  // have. Null if there is no font left.
  scoped_refptr<const SimpleFontData> Next(const HintCharList& hint_list);

  void Reset();

 private:
  enum FallbackStage {
    kFontGroupFonts,
    kFallbackPriorityFonts,
    kSystemFonts,
    kFirstCandidateForNotdefGlyph,
    kOutOfLuck
  };

  // The next font of the stage, or of the one after it. Null if there is none.
  scoped_refptr<const SimpleFontData> NextCandidate(
      const HintCharList& hint_list);
  // Whether the font was not given before. It counts as given after this.
  bool IsUnique(const SimpleFontData& candidate);
  scoped_refptr<const SimpleFontData> UniqueSystemFontForHintList(
      const HintCharList& hint_list);

  const raw_ref<FontCache> cache_;
  const raw_ref<const Font> font_;
  const FontFallbackPriority font_fallback_priority_;
  size_t current_font_data_index_ = 0;
  FallbackStage fallback_stage_ = kFontGroupFonts;
  std::set<UChar32> previously_asked_for_hint_;
  // What makes one of Skia's typefaces another: the face, and whether
  // DirectWrite makes it bolder.
  std::set<std::pair<uint32_t, bool>> unique_fonts_returned_;
  scoped_refptr<const SimpleFontData> first_candidate_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FALLBACK_ITERATOR_H_
