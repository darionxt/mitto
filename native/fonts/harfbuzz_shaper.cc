// Copyright (c) 2012 Google Inc. All rights reserved.
// Copyright (C) 2013 BlackBerry Limited. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright © 2009  Red Hat, Inc.
// Copyright © 2009  Keith Stribley
// Copyright © 2011  Google, Inc.
//
//  This is part of HarfBuzz, a text shaping library.
//
// Permission is hereby granted, without written agreement and without
// license or royalty fees, to use, copy, modify, and distribute this
// software and its documentation for any purpose, provided that the
// above copyright notice and the following two paragraphs appear in
// all copies of this software.
//
// IN NO EVENT SHALL THE COPYRIGHT HOLDER BE LIABLE TO ANY PARTY FOR
// DIRECT, INDIRECT, SPECIAL, INCIDENTAL, OR CONSEQUENTIAL DAMAGES
// ARISING OUT OF THE USE OF THIS SOFTWARE AND ITS DOCUMENTATION, EVEN
// IF THE COPYRIGHT HOLDER HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH
// DAMAGE.
//
// THE COPYRIGHT HOLDER SPECIFICALLY DISCLAIMS ANY WARRANTIES, INCLUDING,
// BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND
// FITNESS FOR A PARTICULAR PURPOSE.  THE SOFTWARE PROVIDED HEREUNDER IS
// ON AN "AS IS" BASIS, AND THE COPYRIGHT HOLDER HAS NO OBLIGATION TO
// PROVIDE MAINTENANCE, SUPPORT, UPDATES, ENHANCEMENTS, OR MODIFICATIONS.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/harfbuzz_shaper.cc
// Upstream: third_party/harfbuzz/src/src/hb-icu.cc

#include "mitto/fonts/harfbuzz_shaper.h"

// clang-format off
#include <hb.h>
#include <hb-cplusplus.hh>
// clang-format on
#include <stddef.h>

#include <algorithm>
#include <ranges>
#include <utility>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/containers/circular_deque.h"
#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "base/memory/raw_span.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/canvas_rotation_in_vertical.h"
#include "mitto/fonts/character.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_data_for_range_set.h"
#include "mitto/fonts/font_fallback_iterator.h"
#include "mitto/fonts/font_features.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/harfbuzz_face.h"
#include "mitto/fonts/layout_locale.h"
#include "mitto/fonts/orientation_iterator.h"
#include "third_party/icu/source/common/unicode/utf16.h"

namespace mitto::fonts {

namespace {

// How far the search for a font has come. The stages with "VS" are those after
// a font had a character but not in the presentation that its variation
// selector asks for, and those that "ignore VS" are a second search, through
// all the fonts again, in which the selectors no longer count.
enum class FallbackFontStage {
  kIntermediate,
  kLast,
  kIntermediateWithVS,
  kLastWithVS,
  kIntermediateIgnoreVS,
  kLastIgnoreVS,
};

enum class ReshapeQueueItemAction { kNextFont, kRange, kReset };

struct ReshapeQueueItem {
  ReshapeQueueItemAction action;
  uint32_t start_index = 0;
  uint32_t num_characters = 0;
};

using ReshapeQueue = base::circular_deque<ReshapeQueueItem>;

// A stretch of a shaped buffer.
struct BufferSlice {
  uint32_t start_character_index = 0;
  uint32_t num_characters = 0;
  size_t start_glyph_index = 0;
  size_t num_glyphs = 0;
};

// What HarfBuzz made of a range of the text, up to `end`.
struct ShapedRange {
  base::raw_span<const hb_glyph_info_t> infos;
  base::raw_span<const hb_glyph_position_t> positions;
  uint32_t end;
};

// hb_icu_script_to_script(), which Chromium's HarfBuzz has in a part of its
// own.
hb_script_t ICUScriptToHBScript(UScriptCode script) {
  return script == USCRIPT_INVALID_CODE
             ? HB_SCRIPT_INVALID
             : hb_script_from_string(uscript_getShortName(script), -1);
}

bool IsLastFontToShape(FallbackFontStage stage) {
  return stage == FallbackFontStage::kLast ||
         stage == FallbackFontStage::kLastIgnoreVS;
}

FallbackFontStage ChangeStageToLast(FallbackFontStage stage) {
  switch (stage) {
    case FallbackFontStage::kIntermediate:
      return FallbackFontStage::kLast;
    case FallbackFontStage::kIntermediateWithVS:
      return FallbackFontStage::kLastWithVS;
    case FallbackFontStage::kIntermediateIgnoreVS:
      return FallbackFontStage::kLastIgnoreVS;
    default:
      return stage;
  }
}

FallbackFontStage ChangeStageToVS(FallbackFontStage stage) {
  switch (stage) {
    case FallbackFontStage::kIntermediate:
      return FallbackFontStage::kIntermediateWithVS;
    case FallbackFontStage::kLast:
      return FallbackFontStage::kLastWithVS;
    case FallbackFontStage::kIntermediateWithVS:
    case FallbackFontStage::kLastWithVS:
      return stage;
    case FallbackFontStage::kIntermediateIgnoreVS:
    case FallbackFontStage::kLastIgnoreVS:
      // Not on the second fallback pass.
      NOTREACHED();
  }
  NOTREACHED();
}

// Shapes the text from `start` to `end`, and leaves the glyphs in `buffer`.
ShapedRange ShapeRange(hb_buffer_t* buffer,
                       std::u16string_view text,
                       uint32_t start,
                       uint32_t end,
                       const std::vector<hb_feature_t>& features,
                       const FontDataForRangeSet& font,
                       hb_language_t language,
                       hb_script_t script,
                       hb_direction_t direction,
                       VariationSelectorMode variation_selector_mode) {
  hb_buffer_reset(buffer);
  static_assert(sizeof(uint16_t) == sizeof(char16_t));
  hb_buffer_add_utf16(buffer, reinterpret_cast<const uint16_t*>(text.data()),
                      base::checked_cast<int>(text.size()), start,
                      base::checked_cast<int>(end - start));
  hb_buffer_set_language(buffer, language);
  hb_buffer_set_script(buffer, script);
  hb_buffer_set_direction(buffer, direction);

  HarfBuzzFace& face = font.font_data->platform_data().GetHarfBuzzFace();
  face.SetVariationSelectorMode(variation_selector_mode);
  face.SetRangeSet(font.range_set.get());
  static constexpr const char* kShapers[] = {"ot", nullptr};
  hb_shape_full(face.GetScaledFont(), buffer, features.data(),
                base::checked_cast<unsigned int>(features.size()), kShapers);
  face.SetRangeSet(nullptr);

  unsigned int num_glyphs = 0;
  const hb_glyph_info_t* const infos =
      hb_buffer_get_glyph_infos(buffer, &num_glyphs);
  const hb_glyph_position_t* const positions =
      hb_buffer_get_glyph_positions(buffer, nullptr);
  // SAFETY: The buffer has that many of both.
  return {.infos = UNSAFE_BUFFERS(base::span(infos, num_glyphs)),
          .positions = UNSAFE_BUFFERS(base::span(positions, num_glyphs)),
          .end = end};
}

// Compute the range indices of consecutive shaped or .notdef glyphs.
// Cluster information for RTL runs becomes reversed, e.g. glyph 0
// has cluster index 5 in a run of 6 characters.
BufferSlice ComputeSlice(const ShapedRange& shaped,
                         TextDirection direction,
                         size_t old_glyph_index,
                         size_t new_glyph_index) {
  const bool is_ltr = direction == TextDirection::kLtr;
  const uint32_t start =
      shaped.infos[is_ltr ? old_glyph_index : new_glyph_index - 1].cluster;
  uint32_t end = shaped.end;
  if (is_ltr && new_glyph_index != shaped.infos.size()) {
    end = shaped.infos[new_glyph_index].cluster;
  } else if (!is_ltr && old_glyph_index != 0) {
    end = shaped.infos[old_glyph_index - 1].cluster;
  }
  return {.start_character_index = start,
          .num_characters = end - start,
          .start_glyph_index = old_glyph_index,
          .num_glyphs = new_glyph_index - old_glyph_index};
}

// Gives the glyphs of a shaped range to the result, and the characters that the
// font lacks to the queue, for the next font.
class ShapeResultExtractor {
 public:
  ShapeResultExtractor(std::u16string_view text,
                       hb_script_t script,
                       ReshapeQueue& reshape_queue,
                       ShapeResultBuilder& result)
      : text_(text),
        script_(script),
        reshape_queue_(reshape_queue),
        result_(result) {}

  void DidChangeFont() { font_cycle_queued_ = false; }

  void Extract(const ShapedRange& shaped,
               const scoped_refptr<const SimpleFontData>& font,
               CanvasRotationInVertical canvas_rotation,
               FallbackFontStage& fallback_stage) {
    enum class ClusterResult { kShaped, kNotDef, kUnknown };
    ClusterResult current_cluster_result = ClusterResult::kUnknown;
    ClusterResult previous_cluster_result = ClusterResult::kUnknown;
    uint32_t previous_cluster = 0;
    uint32_t current_cluster = 0;
    size_t last_change_glyph_index = 0;
    size_t previous_cluster_start_glyph_index = 0;
    if (shaped.infos.empty()) {
      return;
    }

    const auto commit_or_queue = [&](bool is_shaped, size_t from, size_t to) {
      const BufferSlice slice =
          ComputeSlice(shaped, result_->Direction(), from, to);
      // We also commit when we've reached the last resort font.
      if (is_shaped || IsLastFontToShape(fallback_stage)) {
        CommitGlyphs(shaped, font, canvas_rotation, slice);
      } else {
        QueueCharacters(slice, fallback_stage);
      }
    };

    for (size_t glyph_index = 0; glyph_index < shaped.infos.size();
         ++glyph_index) {
      // We proceed by full clusters and determine a shaping result - either
      // kShaped or kNotDef for each cluster.
      const hb_glyph_info_t& glyph = shaped.infos[glyph_index];
      previous_cluster = current_cluster;
      current_cluster = glyph.cluster;
      ClusterResult glyph_result = ClusterResult::kShaped;
      if (glyph.codepoint == kMissingGlyph) {
        glyph_result = ClusterResult::kNotDef;
      } else if (glyph.codepoint ==
                     font->platform_data().GetHarfBuzzFace().space_glyph() &&
                 !IsLastFontToShape(fallback_stage) &&
                 text_[current_cluster] == kIdeographicSpace) {
        // HarfBuzz synthesizes U+3000 IDEOGRAPHIC SPACE using the space glyph.
        // This is not desired for run-splitting, applying features, and for
        // computing `line-height`. crbug.com/1193282
        glyph_result = ClusterResult::kNotDef;
      } else if (glyph.codepoint == kUnmatchedVSGlyphId) {
        fallback_stage = ChangeStageToVS(fallback_stage);
        glyph_result = ClusterResult::kNotDef;
      }

      if (current_cluster != previous_cluster) {
        // We are transitioning to a new cluster (whose shaping result state we
        // have not looked at yet). This means the cluster we just looked at is
        // completely analysed and we can determine whether it was fully shaped
        // and whether that means a state change to the cluster before that one.
        if (previous_cluster_result != current_cluster_result &&
            previous_cluster_result != ClusterResult::kUnknown) {
          // If the most recent cluster is shaped and there is a state change,
          // it means the previous ones were unshaped, and the other way round.
          commit_or_queue(current_cluster_result != ClusterResult::kShaped,
                          last_change_glyph_index,
                          previous_cluster_start_glyph_index);
          last_change_glyph_index = previous_cluster_start_glyph_index;
        }

        // No state change happened, continue.
        previous_cluster_result = current_cluster_result;
        previous_cluster_start_glyph_index = glyph_index;
        // Reset current cluster result.
        current_cluster_result = glyph_result;
      } else {
        // Update and merge current cluster result.
        current_cluster_result =
            glyph_result == ClusterResult::kShaped &&
                    current_cluster_result != ClusterResult::kNotDef
                ? ClusterResult::kShaped
                : ClusterResult::kNotDef;
      }
    }

    // End of the run.
    const bool is_shaped = current_cluster_result == ClusterResult::kShaped;
    if (current_cluster_result != previous_cluster_result &&
        previous_cluster_result != ClusterResult::kUnknown &&
        !IsLastFontToShape(fallback_stage)) {
      // The last cluster in the run still had shaping status different from
      // the cluster(s) before it, we need to submit one shaped and one
      // unshaped segment.
      commit_or_queue(!is_shaped, last_change_glyph_index,
                      previous_cluster_start_glyph_index);
      last_change_glyph_index = previous_cluster_start_glyph_index;
    }
    commit_or_queue(is_shaped, last_change_glyph_index, shaped.infos.size());
  }

 private:
  void CommitGlyphs(const ShapedRange& shaped,
                    const scoped_refptr<const SimpleFontData>& font,
                    CanvasRotationInVertical canvas_rotation,
                    const BufferSlice& slice) {
    result_->InsertRun(
        {.font = font,
         .script = script_,
         .canvas_rotation = canvas_rotation,
         .start = slice.start_character_index,
         .length = slice.num_characters},
        shaped.infos.subspan(slice.start_glyph_index, slice.num_glyphs),
        shaped.positions.subspan(slice.start_glyph_index, slice.num_glyphs));
  }

  void QueueCharacters(const BufferSlice& slice, FallbackFontStage stage) {
    if (!font_cycle_queued_) {
      reshape_queue_->push_back({stage == FallbackFontStage::kLastWithVS
                                     ? ReshapeQueueItemAction::kReset
                                     : ReshapeQueueItemAction::kNextFont});
      font_cycle_queued_ = true;
    }
    DCHECK(slice.num_characters);
    reshape_queue_->push_back({ReshapeQueueItemAction::kRange,
                               slice.start_character_index,
                               slice.num_characters});
  }

  const std::u16string_view text_;
  const hb_script_t script_;
  const raw_ref<ReshapeQueue> reshape_queue_;
  const raw_ref<ShapeResultBuilder> result_;
  bool font_cycle_queued_ = false;
};

// The characters that the next font is for. Unless all of them are needed, they
// go up to the first one that has a script of its own, which is enough to find
// a font by.
FontFallbackIterator::HintCharList CollectFallbackHintChars(
    std::u16string_view text,
    const ReshapeQueue& reshape_queue,
    bool needs_hint_list) {
  FontFallbackIterator::HintCharList hint;
  for (const ReshapeQueueItem& item : reshape_queue) {
    if (item.action == ReshapeQueueItemAction::kNextFont) {
      break;
    }
    const std::u16string_view part =
        text.substr(item.start_index, item.num_characters);
    for (size_t i = 0; i < part.size();) {
      UChar32 character;
      U16_NEXT_OR_FFFD(part, i, part.size(), character);
      hint.push_back(character);
      if (!needs_hint_list && !IsCommonOrInheritedScript(character)) {
        return hint;
      }
    }
  }
  return hint;
}

CanvasRotationInVertical CanvasRotationForRun(
    FontOrientation font_orientation,
    OrientationIterator::RenderOrientation render_orientation,
    const FontDescription& font_description) {
  if (font_orientation == FontOrientation::kVerticalUpright) {
    return font_description.IsSyntheticOblique()
               ? CanvasRotationInVertical::kRotateCanvasUprightOblique
               : CanvasRotationInVertical::kRotateCanvasUpright;
  }

  if (font_orientation == FontOrientation::kVerticalMixed) {
    if (render_orientation == OrientationIterator::kOrientationKeep) {
      return font_description.IsSyntheticOblique()
                 ? CanvasRotationInVertical::kRotateCanvasUprightOblique
                 : CanvasRotationInVertical::kRotateCanvasUpright;
    }
    return font_description.IsSyntheticOblique()
               ? CanvasRotationInVertical::kOblique
               : CanvasRotationInVertical::kRegular;
  }

  return CanvasRotationInVertical::kRegular;
}

// RangeContext::HarfBuzzDirection(): upright text from top to bottom, and the
// rest, turned on its side in vertical text, as horizontal text.
hb_direction_t HarfBuzzDirection(FontOrientation orientation,
                                 CanvasRotationInVertical canvas_rotation,
                                 TextDirection text_direction) {
  hb_direction_t direction =
      IsVerticalAnyUpright(orientation) &&
              IsCanvasRotationInVerticalUpright(canvas_rotation)
          ? HB_DIRECTION_TTB
          : HB_DIRECTION_LTR;
  return text_direction == TextDirection::kRtl ? HB_DIRECTION_REVERSE(direction)
                                               : direction;
}

// The runs that Blink's Shape() cuts the whole of a text into for a font of
// `orientation`. Blink keeps text whose characters all are of Latin-1 in one
// byte each, and then shapes it as one run of Latin that stands as it is,
// whatever the orientation.
std::vector<RunSegmenter::Range> GetSegments(std::u16string_view text,
                                             FontOrientation orientation) {
  if (!text.empty() && std::ranges::all_of(text, [](char16_t character) {
        return character <= 0xFF;
      })) {
    return {{.start = 0,
             .end = base::checked_cast<uint32_t>(text.size()),
             .script = USCRIPT_LATIN}};
  }
  return RunSegmenter::Segment(text, orientation);
}

}  // namespace

HarfBuzzShaper::HarfBuzzShaper(FontCache& cache, std::u16string_view text)
    : cache_(cache),
      text_(text),
      own_segments_(GetSegments(text, FontOrientation::kHorizontal)),
      segments_(own_segments_),
      owns_segments_(true) {}

HarfBuzzShaper::HarfBuzzShaper(FontCache& cache,
                               std::u16string_view text,
                               base::span<const RunSegmenter::Range> segments)
    : cache_(cache), text_(text), segments_(segments) {
  CHECK_EQ(segments_.empty() ? 0u : segments_.back().end, text_.size());
}

HarfBuzzShaper::~HarfBuzzShaper() = default;

// static
std::vector<HarfBuzzShaper::GlyphData> HarfBuzzShaper::GetGlyphData(
    const SimpleFontData& font,
    const LayoutLocale& locale,
    UScriptCode script,
    bool is_horizontal,
    std::u16string_view text) {
  const hb::unique_ptr<hb_buffer_t> buffer(hb_buffer_create());
  const ShapedRange shaped = ShapeRange(
      buffer.get(), text, 0, base::checked_cast<uint32_t>(text.size()), {},
      {.font_data = base::WrapRefCounted(&font)}, locale.HarfBuzzLanguage(),
      ICUScriptToHBScript(script),
      is_horizontal ? HB_DIRECTION_LTR : HB_DIRECTION_TTB,
      VariationSelectorMode::kUseSpecifiedVariationSelector);

  std::vector<GlyphData> glyphs;
  glyphs.reserve(shaped.infos.size());
  for (size_t i = 0; i < shaped.infos.size(); ++i) {
    const hb_glyph_position_t& position = shaped.positions[i];
    const auto along_line = [is_horizontal](hb_position_t x, hb_position_t y) {
      // HarfBuzz counts upwards.
      return is_horizontal ? static_cast<float>(x) / 65536
                           : -static_cast<float>(y) / 65536;
    };
    glyphs.push_back({
        .cluster = shaped.infos[i].cluster,
        .glyph = static_cast<Glyph>(shaped.infos[i].codepoint),
        .advance = along_line(position.x_advance, position.y_advance),
        .offset = along_line(position.x_offset, position.y_offset),
    });
  }
  return glyphs;
}

void HarfBuzzShaper::ShapeSegment(const Font& font,
                                  const RunSegmenter::Range& segment,
                                  HanKerning::Options options,
                                  ShapeResultBuilder& result) const {
  const LayoutLocale& locale = font.description().LocaleOrDefault();
  const hb_language_t language = locale.HarfBuzzLanguage();
  const hb_script_t script = ICUScriptToHBScript(segment.script);
  const std::vector<hb_feature_t> font_features =
      GetFontFeatures(font.description());
  const hb::unique_ptr<hb_buffer_t> buffer(hb_buffer_create());
  // Only the part of the segment in the shaping window is shaped.
  const uint32_t window_start = std::max(result.StartIndex(), segment.start);
  const uint32_t window_end = std::min(result.EndIndex(), segment.end);
  CHECK_GT(window_end, window_start);
  HanKerning han_kerning(text_, window_start, window_end);
  const bool trims_punctuation =
      ShouldTrimAdjacent(font.description().text_spacing_trim);
  FontFallbackIterator fallback_iterator(*cache_, font,
                                         segment.font_fallback_priority);

  ReshapeQueue reshape_queue;
  reshape_queue.push_back({ReshapeQueueItemAction::kNextFont});
  // The first font goes by the style alone, and none of the text asks for it,
  // unless it is one of the page's faces. All of the segment asks for those,
  // so that a character beyond the window may begin the load of one, as in
  // Blink.
  const bool asks_with_segment = fallback_iterator.NeedsHintList();
  const uint32_t first_start = asks_with_segment ? segment.start : window_start;
  const uint32_t first_end = asks_with_segment ? segment.end : window_end;
  reshape_queue.push_back(
      {ReshapeQueueItemAction::kRange, first_start, first_end - first_start});
  ShapeResultExtractor extractor(text_, script, reshape_queue, result);

  FontDataForRangeSet current_font;
  FallbackFontStage fallback_stage = FallbackFontStage::kIntermediate;
  VariationSelectorMode variation_selector_mode =
      VariationSelectorMode::kUseSpecifiedVariationSelector;
  while (!reshape_queue.empty()) {
    const ReshapeQueueItem item = reshape_queue.front();
    reshape_queue.pop_front();

    if (item.action != ReshapeQueueItemAction::kRange) {
      if (item.action == ReshapeQueueItemAction::kReset) {
        // We reached last font in the list, some of the variation sequences
        // are not shaped yet and there is a fonts in the list that has glyphs
        // for the base codepoint of unshaped variation sequences, so we need to
        // restart the fallback queue and ignore the variation selectors.
        DCHECK(fallback_stage == FallbackFontStage::kLastWithVS);
        fallback_iterator.Reset();
        fallback_stage = FallbackFontStage::kIntermediateIgnoreVS;
        variation_selector_mode =
            VariationSelectorMode::kIgnoreVariationSelector;
      }

      const FontFallbackIterator::HintCharList hint = CollectFallbackHintChars(
          text_, reshape_queue, fallback_iterator.NeedsHintList());
      if (hint.empty()) {
        // Give up shaping since we cannot retrieve a font fallback
        // font without a hintlist.
        break;
      }
      current_font = fallback_iterator.Next(hint);
      if (!current_font.font_data) {
        break;
      }
      extractor.DidChangeFont();
      continue;
    }

    if (!fallback_iterator.HasNext()) {
      fallback_stage = ChangeStageToLast(fallback_stage);
    }

    const uint32_t shape_start = std::max(window_start, item.start_index);
    const uint32_t shape_end =
        std::min(window_end, item.start_index + item.num_characters);
    CHECK_GT(shape_end, shape_start);

    const SimpleFontData& font_data = *current_font.font_data;
    const CanvasRotationInVertical canvas_rotation =
        CanvasRotationForRun(font_data.platform_data().Orientation(),
                             segment.render_orientation, font.description());
    const hb_direction_t direction = HarfBuzzDirection(
        font.description().orientation, canvas_rotation, result.Direction());
    std::vector<hb_feature_t> features = font_features;
    bool is_han_kerning_computed = false;
    if (han_kerning.MayApply() && trims_punctuation) {
      const bool is_horizontal = HB_DIRECTION_IS_HORIZONTAL(direction);
      const bool is_at_start = result.StartIndex() == shape_start;
      std::vector<uint32_t> indices;
      is_han_kerning_computed = han_kerning.AppendIndices(
          shape_start, shape_end, font_data, locale, features,
          {.is_horizontal = is_horizontal,
           .is_line_start = options.is_line_start && is_at_start,
           .apply_start = options.apply_start && is_at_start,
           .apply_end = options.apply_end && result.EndIndex() == shape_end},
          indices);
      for (const uint32_t index : indices) {
        features.push_back({.tag = is_horizontal ? HB_TAG('h', 'a', 'l', 't')
                                                 : HB_TAG('v', 'h', 'a', 'l'),
                            .value = 1,
                            .start = index,
                            .end = index + 1});
      }
    }

    const std::vector<hb_feature_t> descriptor_features =
        ToFeatures(font_data.platform_data().key().feature_settings);
    features.insert(features.begin(), descriptor_features.begin(),
                    descriptor_features.end());

    extractor.Extract(ShapeRange(buffer.get(), text_, shape_start, shape_end,
                                 features, current_font, language, script,
                                 direction, variation_selector_mode),
                      current_font.font_data, canvas_rotation, fallback_stage);

    if (is_han_kerning_computed) {
      result.AddUnsafeToBreak(han_kerning.TakeUnsafeToBreakBefore());
      if (!reshape_queue.empty()) {
        han_kerning.PrepareFallback();
      }
    }
  }
}

ShapeResult HarfBuzzShaper::Shape(const Font& font,
                                  TextDirection direction,
                                  uint32_t start,
                                  uint32_t end,
                                  HanKerning::Options options) const {
  CHECK_GE(end, start);
  CHECK_LE(end, text_.size());
  ShapeResultBuilder result(start, end - start, direction);
  if (start == end) {
    return std::move(result).Build();
  }
  // Run segmentation needs to operate on the entire string, regardless of the
  // shaping window (defined by the start and end parameters). Only shape
  // segments overlapping with it, not only those strictly within. The shaper's
  // own segments are of horizontal text, and those of mixed vertical text are
  // cut by orientation too.
  std::vector<RunSegmenter::Range> mixed_segments;
  base::span<const RunSegmenter::Range> segments = segments_;
  if (owns_segments_ &&
      font.description().orientation == FontOrientation::kVerticalMixed) {
    mixed_segments = GetSegments(text_, FontOrientation::kVerticalMixed);
    segments = mixed_segments;
  }
  const auto first = std::ranges::partition_point(
      segments, [start](const RunSegmenter::Range& segment) {
        return segment.end <= start;
      });
  const auto last = std::ranges::partition_point(
      first, segments.end(), [end](const RunSegmenter::Range& segment) {
        return segment.start < end;
      });
  for (const RunSegmenter::Range& segment :
       std::ranges::subrange(first, last)) {
    ShapeSegment(font, segment, options, result);
  }
  return std::move(result).Build();
}

}  // namespace mitto::fonts
