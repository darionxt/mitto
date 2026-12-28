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
// Copyright 2024 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2007-2009 Torch Mobile, Inc.
// Copyright (C) 2011 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result.cc
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_run.h
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_view.cc
// Upstream: third_party/blink/renderer/platform/fonts/shaping/glyph_bounds_accumulator.h
// Upstream: third_party/blink/renderer/platform/fonts/shaping/glyph_data_range.cc
// Upstream: third_party/blink/renderer/platform/text/character_break_iterator.cc

#include "mitto/fonts/shape_result.h"

#include <algorithm>
#include <cmath>
#include <ranges>
#include <tuple>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/numerics/checked_math.h"
#include "base/numerics/clamped_math.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/shape_result_expansion.h"
#include "mitto/fonts/shape_result_spacing.h"
#include "mitto/text/character_break_iterator.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto::fonts {

namespace {

// TextRunLayoutUnit's and InlineLayoutUnit's fraction, which an advance has,
// and LayoutUnit's.
constexpr int kAdvanceBits = 16;
constexpr int kLayoutBits = 6;

float ToFloat(int64_t advance) {
  return static_cast<float>(advance) / (1 << kAdvanceBits);
}

// InlineLayoutUnit::ToCeil().
int32_t CeilToLayoutUnit(int64_t advance) {
  constexpr int64_t kRest = (1 << (kAdvanceBits - kLayoutBits)) - 1;
  return base::saturated_cast<int32_t>((advance + kRest) >>
                                       (kAdvanceBits - kLayoutBits));
}

// LayoutUnit::FromFloatCeil().
int32_t CeilToLayoutUnit(float pixels) {
  return base::saturated_cast<int32_t>(ceilf(pixels * (1 << kLayoutBits)));
}

// How far a glyph moves by space before it.
gfx::Vector2dF OffsetAlong(const ShapedRun& run, int32_t advance) {
  return run.IsHorizontal() ? gfx::Vector2dF(ToFloat(advance), 0)
                            : gfx::Vector2dF(0, ToFloat(advance));
}

// HarfBuzzRunGlyphData::AddAdvance(float).
void AddAdvance(ShapedGlyph& glyph, float value) {
  glyph.advance = base::ClampAdd(
      glyph.advance, base::ClampRound<int32_t>(value * (1 << kAdvanceBits)));
}

int64_t SumAdvances(base::span<const ShapedGlyph> glyphs) {
  int64_t total = 0;
  for (const ShapedGlyph& glyph : glyphs) {
    total += glyph.advance;
  }
  return total;
}

// Checks if the given script is a cursive script. Cursive scripts do not admit
// gaps between their letters for either justification or letter-spacing.
bool IsCursiveScript(hb_script_t script) {
  switch (script) {
    case HB_SCRIPT_ARABIC:
    case HB_SCRIPT_HANIFI_ROHINGYA:
    case HB_SCRIPT_MANDAIC:
    case HB_SCRIPT_MONGOLIAN:
    case HB_SCRIPT_NKO:
    case HB_SCRIPT_PHAGS_PA:
    case HB_SCRIPT_SYRIAC:
      return true;
    default:
      return false;
  }
}

// Checks whether it's safe to break without reshaping before the given glyph of
// a run's.
bool IsSafeToBreakBefore(base::span<const hb_glyph_info_t> infos,
                         size_t i,
                         TextDirection direction) {
  if (direction == TextDirection::kLtr) {
    // Before the first glyph is safe to break.
    if (i == 0) {
      return true;
    }
    // Not at a cluster boundary.
    if (infos[i].cluster == infos[i - 1].cluster) {
      return false;
    }
  } else {
    // Before the first glyph is safe to break.
    if (i == infos.size() - 1) {
      return true;
    }
    // Not at a cluster boundary.
    if (infos[i].cluster == infos[i + 1].cluster) {
      return false;
    }
  }
  // The HB_GLYPH_FLAG_UNSAFE_TO_BREAK flag is set for all glyphs in a
  // given cluster so we only need to check the last one.
  return !(hb_glyph_info_get_glyph_flags(&infos[i]) &
           HB_GLYPH_FLAG_UNSAFE_TO_BREAK);
}

// Blink's GlyphBoundsAccumulator: unites the bounds of a run's glyphs. Fonts
// have them from left to right and downwards, while a ShapeResult has them
// along the line.
class GlyphBoundsAccumulator {
 public:
  explicit GlyphBoundsAccumulator(bool is_horizontal_run)
      : is_horizontal_run_(is_horizontal_run) {}

  void Unite(gfx::RectF bounds_for_glyph,
             float origin,
             const gfx::Vector2dF& glyph_offset) {
    if (bounds_for_glyph.IsEmpty()) [[unlikely]] {
      return;
    }

    // Glyphs are drawn at |origin + offset|. Move glyph_bounds to that point.
    // All positions in hb_glyph_position_t are relative to the current point.
    // https://behdad.github.io/harfbuzz/harfbuzz-Buffers.html#hb-glyph-position-t-struct
    if (is_horizontal_run_) {
      bounds_for_glyph.set_x(bounds_for_glyph.x() + origin);
    } else {
      bounds_for_glyph.set_y(bounds_for_glyph.y() + origin);
    }
    bounds_for_glyph.Offset(glyph_offset);

    if (min_x_ == 0 && max_x_ == 0) [[unlikely]] {
      min_x_ = bounds_for_glyph.x();
      max_x_ = bounds_for_glyph.right();
      min_y_ = bounds_for_glyph.y();
      max_y_ = bounds_for_glyph.bottom();
    } else {
      min_x_ = std::min(min_x_, bounds_for_glyph.x());
      max_x_ = std::max(max_x_, bounds_for_glyph.right());
      min_y_ = std::min(min_y_, bounds_for_glyph.y());
      max_y_ = std::max(max_y_, bounds_for_glyph.bottom());
    }
  }

  gfx::RectF BuildBounds(const FontMetrics& font_metrics) const {
    if (is_horizontal_run_) {
      return gfx::RectF(gfx::PointF(min_x_, min_y_),
                        gfx::SizeF(max_x_ - min_x_, max_y_ - min_y_));
    }
    // The glyph bounding box of a vertical run uses ideographic central
    // baseline. Adjust the box Y position because the bounding box of a
    // ShapeResult uses alphabetic baseline.
    // See diagrams of base lines at
    // https://drafts.csswg.org/css-writing-modes-3/#intro-baselines
    const float baseline_adjust =
        (font_metrics.GetFontHeight(kCentralBaseline).ascent -
         font_metrics.GetFontHeight(kAlphabeticBaseline).ascent)
            .ToFloat();
    return gfx::RectF(gfx::PointF(min_y_, min_x_ + baseline_adjust),
                      gfx::SizeF(max_y_ - min_y_, max_x_ - min_x_));
  }

 private:
  const bool is_horizontal_run_;
  float min_x_ = 0;
  float max_x_ = 0;
  float min_y_ = 0;
  float max_y_ = 0;
};

}  // namespace

void ShapedRun::AddOffsetAt(size_t index, const gfx::Vector2dF& offset) {
  if (offsets.empty()) {
    if (offset.IsZero()) {
      return;
    }
    offsets.resize(glyphs.size());
  }
  offsets[index] += offset;
}

bool ShapedRun::CanMerge(const ShapedRun& other) const {
  return start + length == other.start &&
         canvas_rotation == other.canvas_rotation && font == other.font &&
         script == other.script;
}

ShapedRun ShapedRun::SubRun(uint32_t from,
                            uint32_t to,
                            TextDirection direction) const {
  DCHECK_GT(to, from);
  // The glyphs' characters rise from the left to the right, and fall in text
  // that reads the other way.
  const bool is_ltr = direction == TextDirection::kLtr;
  const auto first =
      std::ranges::partition_point(glyphs, [&](const ShapedGlyph& glyph) {
        return is_ltr ? glyph.character_index < from
                      : glyph.character_index >= to;
      });
  const auto last = std::ranges::partition_point(
      first, glyphs.end(), [&](const ShapedGlyph& glyph) {
        return is_ltr ? glyph.character_index < to
                      : glyph.character_index >= from;
      });
  ShapedRun run{.font = font,
                .script = script,
                .canvas_rotation = canvas_rotation,
                .start = start + from,
                .length = std::min(to - from, length),
                .glyphs = {first, last}};
  for (ShapedGlyph& glyph : run.glyphs) {
    glyph.character_index -= from;
  }
  if (!offsets.empty()) {
    run.offsets.assign(offsets.begin() + (first - glyphs.begin()),
                       offsets.begin() + (last - glyphs.begin()));
  }
  run.width = ToFloat(SumAdvances(run.glyphs));
  return run;
}

ShapeResult::ShapeResult(uint32_t start_index,
                         uint32_t num_characters,
                         TextDirection direction)
    : start_index_(start_index),
      num_characters_(num_characters),
      direction_(direction) {}

ShapeResult::ShapeResult(const ShapeResult&) = default;
ShapeResult& ShapeResult::operator=(const ShapeResult&) = default;
ShapeResult::ShapeResult(ShapeResult&&) = default;
ShapeResult& ShapeResult::operator=(ShapeResult&&) = default;
ShapeResult::~ShapeResult() = default;

void ShapeResult::AppendSegment(const ShapeResultSegment& segment) {
  const ShapeResult& other = *segment.result;
  CHECK(other.direction_ == direction_);
  const uint32_t first = std::max(segment.start_index, other.StartIndex());
  const uint32_t last = std::min(segment.end_index, other.EndIndex());
  CHECK_LE(first, last);
  // Unsigned numbers wrap around, so that this may be one to subtract.
  const uint32_t index_diff = EndIndex() - first;
  num_characters_ += last - first;
  if (first == last) {
    return;
  }
  for (const ShapedRun& run : other.runs_) {
    const uint32_t run_end = run.start + run.length;
    if (last <= run.start || first >= run_end) {
      continue;
    }
    // Unlike with CopyRange(), a part of a run stays one without a glyph too,
    // and no two become one.
    const bool is_whole = first <= run.start && run_end <= last;
    ShapedRun& added = runs_.emplace_back(
        is_whole ? run
                 : run.SubRun(std::max(first, run.start) - run.start,
                              std::min(last, run_end) - run.start, direction_));
    added.start += index_diff;
    width_ += added.width;
  }
}

// static
ShapeResult ShapeResult::Concatenate(
    base::span<const ShapeResultSegment> segments) {
  CHECK(!segments.empty());
  const ShapeResultSegment& first = segments.front();
  ShapeResult joined(std::max(first.start_index, first.result->StartIndex()),
                     /*num_characters=*/0, first.result->Direction());
  // Segments are in logical order, runs are in visual order.
  if (joined.IsLtr()) {
    for (const ShapeResultSegment& segment : segments) {
      joined.AppendSegment(segment);
    }
  } else {
    for (const ShapeResultSegment& segment : std::views::reverse(segments)) {
      joined.AppendSegment(segment);
    }
  }
  return joined;
}

// static
ShapeResult ShapeResult::CreateForTabulationCharacters(
    const Font& font,
    TextDirection direction,
    const text::TabSize& size,
    float position,
    uint32_t start_index,
    uint32_t length) {
  // 2nd and following tabs have the base width, without using |position|.
  return OfSpaces(font.PrimaryFontForTabSize(), direction, start_index, length,
                  font.TabWidth(size, position), font.TabWidth(size));
}

// static
ShapeResult ShapeResult::CreateForSpaces(const Font& font,
                                         TextDirection direction,
                                         uint32_t start_index,
                                         uint32_t length,
                                         float width) {
  return OfSpaces(font.PrimaryFont(), direction, start_index, length, width,
                  /*width_of_others=*/0);
}

// static
ShapeResult ShapeResult::OfSpaces(const SimpleFontData& font_data,
                                  TextDirection direction,
                                  uint32_t start_index,
                                  uint32_t length,
                                  float width_of_first,
                                  float width_of_others) {
  DCHECK_GT(length, 0u);
  const Glyph space_glyph =
      font_data.platform_data().face().GlyphForCharacter(' ').value_or(
          kMissingGlyph);
  const auto to_advance = [](float width) {
    return base::ClampRound<int32_t>(width * (1 << kAdvanceBits));
  };
  ShapedRun run{.font = base::WrapRefCounted(&font_data),
                .start = start_index,
                .length = length};
  run.glyphs.resize(
      length, {.glyph = space_glyph, .advance = to_advance(width_of_others)});
  run.glyphs.front().advance = to_advance(width_of_first);
  for (uint32_t i = 0; i < length; ++i) {
    run.glyphs[i].character_index =
        direction == TextDirection::kLtr ? i : length - 1 - i;
  }
  run.width = ToFloat(SumAdvances(run.glyphs));

  ShapeResult result(start_index, length, direction);
  result.width_ = run.width;
  result.runs_.push_back(std::move(run));
  return result;
}

float ShapeResult::SnappedWidth() const {
  return static_cast<float>(LayoutWidth()) / (1 << kLayoutBits);
}

int32_t ShapeResult::LayoutWidth() const {
  return CeilToLayoutUnit(width_);
}

void ShapeResult::Invalidate() {
  graphemes_.clear();
  character_position_.clear();
}

void ShapeResult::ApplySpacing(const ShapeResultSpacing& spacing) {
  DCHECK(!is_applied_spacing_);
  DCHECK(!is_applied_expansion_);
  is_applied_spacing_ = true;
  if (!spacing.HasSpacing()) {
    return;
  }
  width_ = 0;
  for (ShapedRun& run : runs_) {
    for (size_t i = 0; i < run.glyphs.size(); ++i) {
      ShapedGlyph& glyph = run.glyphs[i];
      // Skip if it's not a grapheme cluster boundary.
      if (i + 1 < run.glyphs.size() &&
          glyph.character_index == run.glyphs[i + 1].character_index) {
        continue;
      }
      glyph.advance = base::ClampAdd(
          glyph.advance,
          spacing.ComputeSpacing(run.start + glyph.character_index,
                                 IsCursiveScript(run.script)));
    }
    run.width = ToFloat(SumAdvances(run.glyphs));
    width_ += run.width;
  }
  Invalidate();
}

int32_t ShapeResult::ApplyExpansion(text::TextJustify method,
                                    ShapeResultExpansion& expansion,
                                    int32_t text_start_offset) {
  DCHECK(!is_applied_expansion_);
  is_applied_expansion_ = true;
  int32_t spacing_after = 0;
  width_ = 0;
  for (ShapedRun& run : runs_) {
    const uint32_t run_start =
        base::CheckAdd(run.start, text_start_offset).ValueOrDie<uint32_t>();
    for (size_t i = 0; i < run.glyphs.size(); ++i) {
      ShapedGlyph& glyph = run.glyphs[i];
      // Skip if it's not a grapheme cluster boundary.
      if (i + 1 < run.glyphs.size() &&
          glyph.character_index == run.glyphs[i + 1].character_index) {
        continue;
      }
      int32_t spacing_before = 0;
      std::tie(spacing_before, spacing_after) =
          expansion.ComputeExpansion(method, run_start + glyph.character_index);
      glyph.advance =
          base::ClampAdd(glyph.advance, spacing_before, spacing_after);
      // `spacing_before` is non-zero only when justifying CJK characters that
      // follow non-CJK characters.
      if (spacing_before) [[unlikely]] {
        run.AddOffsetAt(i, OffsetAlong(run, spacing_before));
      }
    }
    run.width = ToFloat(SumAdvances(run.glyphs));
    width_ += run.width;
  }
  Invalidate();
  return spacing_after;
}

void ShapeResult::ApplyLeadingExpansion(int32_t expansion) {
  if (expansion <= 0) {
    return;
  }
  for (ShapedRun& run : runs_) {
    for (size_t i = 0; i < run.glyphs.size(); ++i) {
      ShapedGlyph& glyph = run.glyphs[i];
      // Skip if it's not a grapheme cluster boundary.
      if (i + 1 < run.glyphs.size() &&
          glyph.character_index == run.glyphs[i + 1].character_index) {
        continue;
      }
      glyph.advance = base::ClampAdd(glyph.advance, expansion);
      run.width += ToFloat(expansion);
      width_ += ToFloat(expansion);
      run.AddOffsetAt(i, OffsetAlong(run, expansion));
      Invalidate();
      return;
    }
  }
  // No glyphs.
  NOTREACHED();
}

void ShapeResult::ApplyTrailingExpansion(int32_t expansion) {
  if (expansion <= 0) {
    return;
  }
  for (ShapedRun& run : std::views::reverse(runs_)) {
    if (run.glyphs.empty()) {
      continue;
    }
    ShapedGlyph& glyph = run.glyphs.back();
    glyph.advance = base::ClampAdd(glyph.advance, expansion);
    run.width += ToFloat(expansion);
    width_ += ToFloat(expansion);
    Invalidate();
    return;
  }
  // No glyphs.
  NOTREACHED();
}

ShapeResult::AutoSpacingAfter::AutoSpacingAfter() = default;

// A copy, as of a part, does not know where the space is.
ShapeResult::AutoSpacingAfter::AutoSpacingAfter(const AutoSpacingAfter&) {}

ShapeResult::AutoSpacingAfter& ShapeResult::AutoSpacingAfter::operator=(
    const AutoSpacingAfter&) {
  flags.clear();
  return *this;
}

ShapeResult::AutoSpacingAfter::AutoSpacingAfter(AutoSpacingAfter&&) = default;

ShapeResult::AutoSpacingAfter& ShapeResult::AutoSpacingAfter::operator=(
    AutoSpacingAfter&&) = default;

ShapeResult::AutoSpacingAfter::~AutoSpacingAfter() = default;

bool ShapeResult::HasAutoSpacingAfter(uint32_t index) const {
  if (!has_auto_spacing_after_.flags.empty() && index >= StartIndex() &&
      index < EndIndex()) {
    return has_auto_spacing_after_.flags[index - StartIndex()];
  }
  return false;
}

bool ShapeResult::HasAutoSpacingBefore(uint32_t index) const {
  return HasAutoSpacingAfter(index - 1);
}

void ShapeResult::ApplyTextAutoSpacing(
    base::span<const OffsetWithSpacing> offsets_with_spacing) {
  // `offsets_with_spacing` must be non-empty, ascending list without the same
  // offsets.
  DCHECK(!offsets_with_spacing.empty());
  DCHECK(std::ranges::adjacent_find(
             offsets_with_spacing,
             [](const OffsetWithSpacing& lhs, const OffsetWithSpacing& rhs) {
               return lhs.offset >= rhs.offset;
             }) == offsets_with_spacing.end());
  DCHECK_GE(offsets_with_spacing.front().offset, StartIndex());
  DCHECK_LE(offsets_with_spacing.back().offset, EndIndex());

  if (has_auto_spacing_after_.flags.empty()) {
    has_auto_spacing_after_.flags.resize(num_characters_);
  }
  if (IsLtr()) [[likely]] {
    ApplyTextAutoSpacingCore<TextDirection::kLtr>(offsets_with_spacing.begin(),
                                                  offsets_with_spacing.end());
  } else {
    ApplyTextAutoSpacingCore<TextDirection::kRtl>(offsets_with_spacing.rbegin(),
                                                  offsets_with_spacing.rend());
  }
  // Blink computes the width from all the advances again, as the places of the
  // characters are.
  int64_t total_advance = 0;
  for (const ShapedRun& run : runs_) {
    total_advance += SumAdvances(run.glyphs);
  }
  width_ = ToFloat(total_advance);
  Invalidate();
}

template <TextDirection kDirection, typename Iterator>
void ShapeResult::ApplyTextAutoSpacingCore(Iterator offset_begin,
                                           Iterator offset_end) {
  DCHECK(offset_begin != offset_end);
  Iterator current_offset = offset_begin;
  if (current_offset->offset == StartIndex()) [[unlikely]] {
    // Enter this branch if the previous item's direction is RTL and current
    // item's direction is LTR. In this case, spacing cannot be added to the
    // advance of the previous run, otherwise it might be a wrong position after
    // line break. Instead, the spacing is added to the offset of the first run.
    if (Direction() == TextDirection::kRtl) {
      // TODO(https://crbug.com/1463890): Here should be item's direction !=
      // base direction .
      ++current_offset;
    } else {
      for (ShapedRun& run : runs_) {
        if (run.glyphs.empty()) [[unlikely]] {
          continue;
        }
        DCHECK_EQ(run.start, current_offset->offset);
        const gfx::Vector2dF glyph_offset =
            run.IsHorizontal() ? gfx::Vector2dF(current_offset->spacing, 0)
                               : gfx::Vector2dF(0, current_offset->spacing);
        size_t last_glyph_of_first_char = 0;
        for (size_t i = 0; i < run.glyphs.size(); ++i) {
          if (run.glyphs[i].character_index != 0) {
            break;
          }
          // As in Blink, the spacing takes the place of the glyph's own offset.
          if (!run.offsets.empty()) {
            run.offsets[i] = gfx::Vector2dF();
          }
          run.AddOffsetAt(i, glyph_offset);
          last_glyph_of_first_char = i;
        }
        AddAdvance(run.glyphs[last_glyph_of_first_char],
                   current_offset->spacing);
        run.width += current_offset->spacing;
        ++current_offset;
        break;
      }
    }
  }

  for (ShapedRun& run : runs_) {
    if (current_offset == offset_end) {
      break;
    }
    uint32_t offset = current_offset->offset;
    DCHECK_GE(offset, run.start);
    uint32_t offset_in_run = offset - run.start;
    if (offset_in_run > run.length) {
      continue;
    }

    float total_space_for_run = 0;
    std::vector<ShapedGlyph>& glyphs = run.glyphs;
    for (size_t i = 0; i < glyphs.size(); ++i) {
      // `character_index` may repeat or skip. Add the spacing to the glyph
      // before the first one that is equal to or greater than `offset_in_run`.
      const uint32_t next_character_index =
          i + 1 < glyphs.size() ? glyphs[i + 1].character_index : run.length;
      bool should_add_spacing;
      if constexpr (kDirection == TextDirection::kLtr) {
        // In the following example, add the spacing to the glyph 2 if the
        // `offset_in_run` is 1, 2, or 3.
        //   Glyph|0|1|2|3|4|5|
        //   Char |0|0|0|3|3|4|
        should_add_spacing = next_character_index >= offset_in_run;
      } else {
        // TODO(crbug.com/1463890): RTL might need more considerations, both
        // the protocol and the logic.
        // In the following example, add the spacing to the glyph 2 if the
        // `offset_in_run` is 1, 2, or 3.
        //   Glyph|0|1|2|3|4|5|
        //   Char |4|3|3|0|0|0|
        if (offset_in_run == run.length) {
          // Except when adding to the end of the run. In that case, add to the
          // last glyph.
          should_add_spacing = i == glyphs.size() - 1;
        } else {
          should_add_spacing = next_character_index < offset_in_run;
        }
      }
      if (should_add_spacing) {
        AddAdvance(glyphs[i], current_offset->spacing);
        total_space_for_run += current_offset->spacing;

        const uint32_t before = offset - 1 - StartIndex();
        DCHECK(!has_auto_spacing_after_.flags[before]);
        has_auto_spacing_after_.flags[before] = true;

        if (++current_offset == offset_end) {
          break;
        }
        offset = current_offset->offset;
        DCHECK_GE(offset, run.start);
        offset_in_run = offset - run.start;
      }
    }
    run.width += total_space_for_run;
  }
}

ShapeResult ShapeResult::UnapplyAutoSpacing(float spacing_width,
                                            uint32_t start_index,
                                            uint32_t break_index) const {
  DCHECK_GE(start_index, StartIndex());
  DCHECK_GT(break_index, start_index);
  DCHECK_LE(break_index, EndIndex());
  DCHECK(HasAutoSpacingBefore(break_index));

  // Create a `ShapeResult` for the character before `break_index`.
  ShapeResult sub_range = SubRange(start_index, break_index);

  // Remove the auto-spacing from the last glyph.
  for (ShapedRun& run : std::views::reverse(sub_range.runs_)) {
    if (run.glyphs.empty()) [[unlikely]] {
      continue;
    }
    ShapedGlyph& last_glyph = run.glyphs.back();
    DCHECK_GE(ToFloat(last_glyph.advance), spacing_width);
    AddAdvance(last_glyph, -spacing_width);
    run.width -= spacing_width;
    sub_range.width_ -= spacing_width;
    break;
  }
  sub_range.Invalidate();
  return sub_range;
}

uint32_t ShapeResult::AdjustOffsetForAutoSpacing(float spacing_width,
                                                 uint32_t index,
                                                 int32_t position) const {
  CHECK_EQ(character_position_.size(), NumCharacters());
  DCHECK(HasAutoSpacingAfter(index));
  DCHECK_GE(index, StartIndex());
  uint32_t offset = index - StartIndex();
  DCHECK_LT(offset, NumCharacters());
  const auto x_position_at = [this](uint32_t i) {
    return static_cast<float>(character_position_[i].x_position) /
           (1 << kLayoutBits);
  };
  // If the next character fits in `position + spacing_width`, then advance
  // the break offset. The auto-spacing at line edges will be removed by
  // `UnapplyAutoSpacing`.
  float x = static_cast<float>(position) / (1 << kLayoutBits);
  if (IsLtr()) {
    x += spacing_width;
    if (offset + 1 < NumCharacters()) {
      if (x_position_at(offset + 1) <= x) {
        ++offset;
      }
    } else if (Width() <= x) {
      offset = NumCharacters();
    }
  } else {
    x -= spacing_width;
    if (offset + 1 < NumCharacters()) {
      if (x_position_at(offset + 1) >= x) {
        ++offset;
      }
    } else if (Width() <= -x) {
      offset = NumCharacters();
    }
  }
  return offset + StartIndex();
}

std::optional<gfx::RectF> ShapeResult::ComputeInkBounds() const {
  gfx::RectF ink_bounds;
  float run_advance = 0;
  for (const ShapedRun& run : runs_) {
    const bool is_horizontal = run.IsHorizontal();
    GlyphBoundsAccumulator bounds(is_horizontal);
    // InlineLayoutUnit::FromFloatCeil().
    int64_t origin =
        base::ClampCeil<int64_t>(run_advance * float{1 << kAdvanceBits});
    for (size_t i = 0; i < run.glyphs.size(); ++i) {
      const std::optional<gfx::RectF> glyph_bounds =
          run.font->BoundsForGlyph(run.glyphs[i].glyph);
      if (!glyph_bounds) {
        return std::nullopt;
      }
      bounds.Unite(*glyph_bounds, ToFloat(origin),
                   run.offsets.empty() ? gfx::Vector2dF() : run.offsets[i]);
      origin += run.glyphs[i].advance;
    }
    if (!run.glyphs.empty()) {
      ink_bounds.Union(bounds.BuildBounds(run.font->metrics()));
    }
    run_advance += run.width;
  }
  return ink_bounds;
}

bool ShapeResult::IsStartSafeToBreak() const {
  // Empty is likely a |SubRange| at the middle of a cluster or a ligature.
  if (runs_.empty()) {
    return false;
  }
  const ShapedRun& run = IsLtr() ? runs_.front() : runs_.back();
  if (run.glyphs.empty()) {
    return false;
  }
  const ShapedGlyph& glyph = IsLtr() ? run.glyphs.front() : run.glyphs.back();
  return glyph.is_safe_to_break_before &&
         // If the glyph for the first character is missing, consider not safe.
         StartIndex() == run.start + glyph.character_index;
}

uint32_t ShapeResult::NextSafeToBreakOffset(const ShapedRun& run,
                                            uint32_t offset) const {
  const auto is_safe = [offset](const ShapedGlyph& glyph) {
    return glyph.is_safe_to_break_before && glyph.character_index >= offset;
  };
  if (IsLtr()) {
    const auto glyph = std::ranges::find_if(run.glyphs, is_safe);
    if (glyph != run.glyphs.end()) {
      return glyph->character_index;
    }
  } else {
    const auto glyph =
        std::find_if(run.glyphs.rbegin(), run.glyphs.rend(), is_safe);
    if (glyph != run.glyphs.rend()) {
      return glyph->character_index;
    }
  }
  // Next safe break is at the end of the run.
  return run.length;
}

uint32_t ShapeResult::PreviousSafeToBreakOffset(const ShapedRun& run,
                                                uint32_t offset) const {
  if (offset >= run.length) {
    return run.length;
  }
  const auto is_safe = [offset](const ShapedGlyph& glyph) {
    return glyph.is_safe_to_break_before && glyph.character_index <= offset;
  };
  if (IsLtr()) {
    const auto glyph =
        std::find_if(run.glyphs.rbegin(), run.glyphs.rend(), is_safe);
    if (glyph != run.glyphs.rend()) {
      return glyph->character_index;
    }
  } else {
    const auto glyph = std::ranges::find_if(run.glyphs, is_safe);
    if (glyph != run.glyphs.end()) {
      return glyph->character_index;
    }
  }
  // Next safe break is at the start of the run, as in Blink, though trimmed
  // punctuation there may go by the run before it.
  return 0;
}

uint32_t ShapeResult::NextSafeToBreakOffset(uint32_t index) const {
  for (size_t i = 0; i < runs_.size(); ++i) {
    const ShapedRun& run = runs_[i];
    if (index >= run.start) {
      const uint32_t offset = index - run.start;
      if (offset < run.length) {
        return NextSafeToBreakOffset(run, offset) + run.start;
      }
      if (IsRtl()) {
        return i == 0 ? run.start + run.length : runs_[i - 1].start;
      }
    } else if (IsLtr()) {
      return run.start;
    }
  }
  return EndIndex();
}

uint32_t ShapeResult::PreviousSafeToBreakOffset(uint32_t index) const {
  for (size_t i = runs_.size(); i-- > 0;) {
    const ShapedRun& run = runs_[i];
    if (index >= run.start) {
      const uint32_t offset = index - run.start;
      if (offset <= run.length) {
        return PreviousSafeToBreakOffset(run, offset) + run.start;
      }
      if (IsLtr()) {
        return run.start + run.length;
      }
    } else if (IsRtl()) {
      if (i + 1 == runs_.size()) {
        return run.start;
      }
      return runs_[i + 1].start + runs_[i + 1].length;
    }
  }
  return StartIndex();
}

void ShapeResult::EnsureGraphemes(std::u16string_view text) const {
  CHECK_EQ(NumCharacters(), text.size());
  if (!graphemes_.empty()) {
    return;
  }
  for (const ShapedRun& run : runs_) {
    DCHECK_GE(run.start, StartIndex());
    graphemes_.push_back(text::GraphemesClusterList(
        text.substr(run.start - StartIndex(), run.length)));
  }
}

uint32_t ShapeResult::NumGraphemes(size_t run,
                                   uint32_t start,
                                   uint32_t end) const {
  if (graphemes_.empty() || start >= runs_[run].length) {
    return 0;
  }
  const Graphemes& graphemes = graphemes_[run];
  CHECK_LT(start, end);
  return graphemes[end - 1] - graphemes[start] + 1;
}

// Returns the X position from the beginning of the run to the beginning of the
// cluster of glyphs for X character. For RTL, beginning means the right most
// side of the cluster. Characters may spawn multiple glyphs. In the case that
// multiple characters form a Unicode grapheme cluster, we distribute the width
// of the grapheme cluster among the number of cursor positions returned by
// cursor-based TextBreakIterator.
float ShapeResult::XPositionForOffset(
    size_t run_index,
    uint32_t offset,
    AdjustMidCluster adjust_mid_cluster) const {
  const ShapedRun& run = runs_[run_index];
  DCHECK_LE(offset, run.length);

  // In this context, a glyph sequence is a sequence of glyphs that shares the
  // same character_index and therefore represent the same interval of source
  // characters, [glyph_sequence_start, glyph_sequence_end).
  uint32_t glyph_sequence_start = 0;
  uint32_t glyph_sequence_end = run.length;
  // the advance of the current glyph sequence.
  int64_t glyph_sequence_advance = 0;
  // the accumulated advance up to the current glyph sequence.
  int64_t accumulated_position = 0;

  if (IsLtr()) {
    for (const ShapedGlyph& glyph : run.glyphs) {
      // If this glyph is still part of the same glyph sequence for the grapheme
      // cluster at character index glyph_sequence_start, add its advance to the
      // glyph_sequence's advance.
      if (glyph_sequence_start == glyph.character_index) {
        glyph_sequence_advance += glyph.advance;
        continue;
      }

      // We are about to move out of a glyph sequence that contains offset, so
      // the current glyph sequence is the one we are looking for.
      if (glyph_sequence_start <= offset && offset < glyph.character_index) {
        glyph_sequence_end = glyph.character_index;
        break;
      }

      glyph_sequence_start = glyph.character_index;
      // Since we always update glyph_sequence_end when we break, set this to
      // last_character in case this is the final iteration of the loop.
      glyph_sequence_end = run.length;
      accumulated_position += glyph_sequence_advance;
      glyph_sequence_advance = glyph.advance;
    }
  } else {
    glyph_sequence_start = run.length;
    for (const ShapedGlyph& glyph : run.glyphs) {
      if (glyph_sequence_start == glyph.character_index) {
        glyph_sequence_advance += glyph.advance;
        continue;
      }
      if (glyph_sequence_start <= offset && offset < glyph_sequence_end) {
        break;
      }
      glyph_sequence_end = glyph_sequence_start;
      glyph_sequence_start = glyph.character_index;
      accumulated_position += glyph_sequence_advance;
      glyph_sequence_advance = glyph.advance;
    }

    // If |offset| precedes every glyph in this run, the leading characters have
    // no glyph of their own. Extend the logically first glyph sequence down to
    // the start of the run so that it contains |offset|.
    if (glyph_sequence_start > offset) {
      glyph_sequence_start = 0;
    }
  }

  // Determine if the offset is at the beginning of the current glyph sequence.
  bool is_offset_at_glyph_sequence_start = offset == glyph_sequence_start;

  // We calculate the number of Unicode grapheme clusters (actually cursor
  // position stops) on the subset of characters. We use this to divide
  // glyph_sequence_advance by the number of unicode grapheme clusters this
  // glyph sequence was shaped for, and thus linearly interpolate the cursor
  // position based on accumulated position and a fraction of
  // glyph_sequence_advance.
  const uint32_t graphemes =
      NumGraphemes(run_index, glyph_sequence_start, glyph_sequence_end);
  if (graphemes > 1) {
    const uint32_t next_offset = offset + (offset == run.length ? 0 : 1);
    const uint32_t num_graphemes_to_offset =
        NumGraphemes(run_index, glyph_sequence_start, next_offset) - 1;
    // Check if the offset is at the beginning of the specific grapheme cluster
    // in the broken glyphs.
    if (offset > 0) {
      is_offset_at_glyph_sequence_start =
          NumGraphemes(run_index, offset - 1, next_offset) != 1;
    }
    glyph_sequence_advance /= graphemes;
    const uint32_t num_graphemes_from_left =
        IsLtr() ? num_graphemes_to_offset
                : graphemes - num_graphemes_to_offset - 1;
    accumulated_position += glyph_sequence_advance * num_graphemes_from_left;
  }

  // Re-adapt based on adjust_mid_cluster. On LTR, if we want AdjustToEnd and
  // offset is not at the beginning, we need to jump to the right side of the
  // grapheme. On RTL, if we want AdjustToStart and offset is not at the end, we
  // need to jump to the left side of the grapheme.
  if (adjust_mid_cluster == AdjustMidCluster::kToEnd &&
      !is_offset_at_glyph_sequence_start) {
    accumulated_position +=
        IsLtr() ? glyph_sequence_advance : -glyph_sequence_advance;
  }
  if (IsRtl()) {
    // For RTL, we return the right side.
    accumulated_position += glyph_sequence_advance;
  }
  return ToFloat(accumulated_position);
}

// In some ways, this is the reverse of XPositionForOffset. Given a target pixel
// distance on screen space, returns a character index for the end of the
// interval that would be included within that space. `break_glyphs` controls
// whether we use grapheme information to break glyphs into grapheme clusters
// and return character that are a part of a glyph.
void ShapeResult::CharacterIndexForXPosition(size_t run_index,
                                             float target_x,
                                             bool break_glyphs,
                                             GlyphIndexResult& result) const {
  const ShapedRun& run = runs_[run_index];
  // on RTL, we start on the last index.
  uint32_t glyph_sequence_start = IsRtl() ? run.length : 0;
  uint32_t glyph_sequence_end = run.length;

  for (const ShapedGlyph& glyph : run.glyphs) {
    // If the glyph is part of the same sequence, we just accumulate the
    // advance.
    if (glyph_sequence_start == glyph.character_index) {
      result.advance += ToFloat(glyph.advance);
      continue;
    }

    // Since we are about to move to the next sequence of glyphs, check if
    // the target falls inside it, if it does, we found our sequence.
    if (result.origin_x + result.advance > target_x) {
      if (IsLtr()) {
        glyph_sequence_end = glyph.character_index;
      }
      break;
    }

    // Move to the next sequence, update accumulated_x.
    if (IsRtl()) {
      // Notice that on RTL, as we move to our next sequence, we already know
      // both bounds. Nonetheless, we still need to move forward so we can
      // capture all glyphs of this sequence.
      glyph_sequence_end = glyph_sequence_start;
    }
    glyph_sequence_start = glyph.character_index;
    result.origin_x += result.advance;
    result.advance = ToFloat(glyph.advance);
  }

  // At this point, we have [glyph_sequence_start, glyph_sequence_end)
  // representing a sequence of glyphs. We linearly interpolate how much space
  // each character takes, and reduce the sequence to only match the character
  // size. A step is one code unit, as in Blink, also where the graphemes of the
  // sequence have more.
  if (break_glyphs && glyph_sequence_end > glyph_sequence_start) {
    const uint32_t graphemes =
        NumGraphemes(run_index, glyph_sequence_start, glyph_sequence_end);
    if (graphemes > 1) {
      const float unit_size = result.advance / graphemes;
      const uint32_t step =
          base::ClampFloor<uint32_t>((target_x - result.origin_x) / unit_size);
      const uint32_t final_size =
          (glyph_sequence_end - glyph_sequence_start) / graphemes;
      result.origin_x += unit_size * step;
      if (IsLtr()) {
        glyph_sequence_start += step;
        glyph_sequence_end = glyph_sequence_start + final_size;
      } else {
        glyph_sequence_end -= step;
        glyph_sequence_start = glyph_sequence_end - final_size;
      }
      result.advance = unit_size;
    }
  }

  result.left_character_index =
      IsLtr() ? glyph_sequence_start : glyph_sequence_end;
  result.right_character_index =
      IsLtr() ? glyph_sequence_end : glyph_sequence_start;
}

// If the position is outside of the result, returns the start or the end offset
// depends on the position.
//
// Offsets count the characters of the runs before, as in Blink, though a font
// without a space has no glyph and no run for a text of U+200B alone.
ShapeResult::GlyphIndexResult ShapeResult::OffsetForPosition(
    float target_x,
    bool break_glyphs) const {
  GlyphIndexResult result;
  if (target_x <= 0) {
    if (IsRtl()) {
      result.left_character_index = result.right_character_index =
          NumCharacters();
    }
    return result;
  }

  uint32_t characters_so_far = IsRtl() ? NumCharacters() : 0;
  float current_x = 0;
  for (size_t i = 0; i < runs_.size(); ++i) {
    const ShapedRun& run = runs_[i];
    if (IsRtl()) {
      characters_so_far -= run.length;
    }
    const float offset_for_run = target_x - current_x;
    if (offset_for_run >= 0 && offset_for_run < run.width) {
      // The x value in question is within this script run.
      CharacterIndexForXPosition(i, offset_for_run, break_glyphs, result);
      result.left_character_index += characters_so_far;
      result.right_character_index += characters_so_far;
      result.origin_x += current_x;
      return result;
    }
    if (IsLtr()) {
      characters_so_far += run.length;
    }
    current_x += run.width;
  }

  if (IsLtr()) {
    result.left_character_index = result.right_character_index =
        characters_so_far;
  }
  return result;
}

uint32_t ShapeResult::OffsetForPosition(float x) const {
  // Blink asks to break the glyphs, but of a copy that has no graphemes yet, so
  // it never does. Here EnsureGraphemes() may have been called before.
  const GlyphIndexResult result = OffsetForPosition(x, /*break_glyphs=*/false);

  // For LTR, the offset is always the left one. For RTL the offset is the right
  // one, except that the interval is open on other side. So in case we are
  // exactly at the boundary, we return the left index.
  return IsLtr() || x == result.origin_x ? result.left_character_index
                                         : result.right_character_index;
}

uint32_t ShapeResult::CaretOffsetForHitTest(float x,
                                            std::u16string_view text) const {
  EnsureGraphemes(text);
  const GlyphIndexResult result = OffsetForPosition(x, /*break_glyphs=*/true);
  return x - result.origin_x <= result.advance / 2
             ? result.left_character_index
             : result.right_character_index;
}

uint32_t ShapeResult::OffsetToFit(float x, TextDirection line_direction) const {
  const GlyphIndexResult result = OffsetForPosition(x, /*break_glyphs=*/false);
  return line_direction == TextDirection::kLtr || x == result.origin_x
             ? result.left_character_index
             : result.right_character_index;
}

float ShapeResult::PositionForOffset(
    uint32_t absolute_offset,
    AdjustMidCluster adjust_mid_cluster) const {
  // The absolute_offset argument represents the offset for the entire
  // ShapeResult while offset counts down the remaining offset as runs are
  // processed.
  uint32_t offset = absolute_offset;
  if (IsRtl() && offset < NumCharacters()) {
    // Convert logical offsets to visual offsets, because results are in
    // logical order while runs are in visual order.
    offset = NumCharacters() - offset - 1;
  }

  float x = 0;
  for (size_t i = 0; i < runs_.size(); ++i) {
    const ShapedRun& run = runs_[i];
    if (offset < run.length) {
      return XPositionForOffset(i, IsRtl() ? run.length - offset - 1 : offset,
                                adjust_mid_cluster) +
             x;
    }
    offset -= run.length;
    x += run.width;
  }

  // The position in question might be just after the text.
  return absolute_offset == NumCharacters() && IsLtr() ? width_ : 0;
}

float ShapeResult::CaretPositionForOffset(
    uint32_t offset,
    std::u16string_view text,
    AdjustMidCluster adjust_mid_cluster) const {
  EnsureGraphemes(text);
  return PositionForOffset(offset, adjust_mid_cluster);
}

void ShapeResult::EnsurePositionData() const {
  if (!character_position_.empty()) {
    return;
  }
  character_position_.resize(num_characters_);

  uint32_t next_character_index = 0;
  int64_t total_advance = 0;
  int32_t last_x_position = 0;
  // Multiple glyphs may have the same character index and not all character
  // indices may have glyphs. For character indices without glyphs set the
  // x-position to that of the nearest preceding glyph in the logical order;
  // i.e., the last position for LTR or this position for RTL.
  const auto fill_up_to = [&](uint32_t end) {
    const int32_t x_position =
        IsLtr() ? last_x_position : CeilToLayoutUnit(total_advance);
    for (uint32_t i = next_character_index; i < end; ++i) {
      character_position_[i] = {.x_position = x_position};
    }
  };

  // Iterate runs/glyphs in the visual order; i.e., from the left edge
  // regardless of the directionality, so that |x_position| is always in
  // ascending order.
  for (const ShapedRun& run : runs_) {
    for (const ShapedGlyph& glyph : run.glyphs) {
      const uint32_t logical_index =
          run.start + glyph.character_index - start_index_;
      CHECK_LT(logical_index, num_characters_);
      // Make |character_index| to the visual offset.
      const uint32_t character_index =
          IsRtl() ? num_characters_ - logical_index - 1 : logical_index;

      // If this glyph is the first glyph of a new cluster, set the data.
      // Otherwise it is already set. Do not overwrite.
      if (next_character_index <= character_index) {
        fill_up_to(character_index);
        last_x_position = CeilToLayoutUnit(total_advance);
        character_position_[character_index] = {
            .x_position = last_x_position,
            .is_cluster_base = true,
            .safe_to_break_before = glyph.is_safe_to_break_before};
      }
      total_advance += glyph.advance;
      next_character_index = character_index + 1;
    }
  }
  fill_up_to(num_characters_);
  width_ = ToFloat(total_advance);
}

uint32_t ShapeResult::CachedOffsetForPosition(int32_t x) const {
  // At or before start, return offset *of* the first character.
  // At or beyond the end, return offset *after* the last character.
  const uint32_t length = NumCharacters();
  if (x <= 0) {
    return IsLtr() ? 0 : length;
  }
  if (static_cast<float>(x) / (1 << kLayoutBits) >= width_) {
    return IsLtr() ? length : 0;
  }
  CHECK_EQ(character_position_.size(), length);

  // Do a binary search to find the largest x-position that is less than or
  // equal to the supplied x value. A negative letter spacing may leave the
  // positions unsorted, so what is found goes by the search itself.
  uint32_t low = 0;
  uint32_t high = length - 1;
  while (low <= high) {
    const uint32_t midpoint = low + (high - low) / 2;
    const int32_t x_position = character_position_[midpoint].x_position;
    if (x < x_position) {
      if (midpoint == 0) {
        break;
      }
      high = midpoint - 1;
    } else if (midpoint + 1 < length &&
               character_position_[midpoint + 1].x_position <= x) {
      low = midpoint + 1;
    } else if (IsLtr()) {
      return midpoint;
    } else {
      // The border belongs to the logical next character.
      return x_position == x ? length - midpoint : length - midpoint - 1;
    }
  }
  return 0;
}

int32_t ShapeResult::CachedPositionForOffset(uint32_t offset) const {
  const uint32_t length = NumCharacters();
  DCHECK_LE(offset, length);
  CHECK_EQ(character_position_.size(), length);
  if (IsLtr()) {
    return offset < length ? character_position_[offset].x_position
                           : CeilToLayoutUnit(width_);
  }
  if (offset >= length) {
    return 0;
  }
  // Return the left edge of the next character because in RTL, the position
  // is the right edge of the character.
  for (uint32_t visual_offset = length - offset - 1; visual_offset + 1 < length;
       ++visual_offset) {
    if (character_position_[visual_offset].is_cluster_base) {
      return character_position_[visual_offset + 1].x_position;
    }
  }
  return CeilToLayoutUnit(width_);
}

int32_t ShapeResult::CachedWidth(uint32_t start_index,
                                 uint32_t end_index) const {
  const int32_t start = CachedPositionForOffset(start_index - StartIndex());
  const int32_t end = CachedPositionForOffset(end_index - StartIndex());
  return IsLtr() ? end - start : start - end;
}

uint32_t ShapeResult::CachedNextSafeToBreakOffset(uint32_t index) const {
  if (IsRtl()) {
    return NextSafeToBreakOffset(index);
  }
  DCHECK_LE(StartIndex(), index);
  CHECK_EQ(character_position_.size(), NumCharacters());
  for (uint32_t i = index - StartIndex(); i < NumCharacters(); ++i) {
    if (character_position_[i].safe_to_break_before) {
      return StartIndex() + i;
    }
  }
  // Next safe break is at the end of the run.
  return EndIndex();
}

uint32_t ShapeResult::CachedPreviousSafeToBreakOffset(uint32_t index) const {
  if (IsRtl()) {
    return PreviousSafeToBreakOffset(index);
  }
  DCHECK_LE(StartIndex(), index);
  CHECK_EQ(character_position_.size(), NumCharacters());
  // Assume it is always safe to break at the end of the run.
  if (index >= EndIndex()) {
    return EndIndex();
  }
  for (uint32_t i = index - StartIndex() + 1; i > 0; --i) {
    if (character_position_[i - 1].safe_to_break_before) {
      return StartIndex() + i - 1;
    }
  }
  // Previous safe break is at the start of the run.
  return StartIndex();
}

void ShapeResult::CopyRange(uint32_t start_index,
                            uint32_t end_index,
                            ShapeResult& target) const {
  DCHECK(target.direction_ == direction_);
  target.is_applied_spacing_ |= is_applied_spacing_;
  target.is_applied_expansion_ |= is_applied_expansion_;
  target.Invalidate();

  // When |target| is empty, its character indexes are the specified sub range
  // of |this|. Otherwise the character indexes are renumbered to be continuous.
  const uint32_t first = std::max(start_index, StartIndex());
  const uint32_t last = std::min(end_index, EndIndex());
  DCHECK_LE(first, last);
  uint32_t index_diff = 0;
  if (target.num_characters_ == 0) {
    target.start_index_ = start_index;
  } else {
    // Unsigned numbers wrap around, so that this may be one to subtract.
    index_diff = target.EndIndex() - first;
  }
  target.num_characters_ += last - first;
  if (first == last) {
    return;
  }

  const size_t size_before = target.runs_.size();
  bool should_merge = size_before != 0;
  const auto first_run =
      std::ranges::partition_point(runs_, [&](const ShapedRun& run) {
        return IsLtr() ? run.start + run.length <= first : run.start >= last;
      });
  const auto last_run = std::ranges::partition_point(
      first_run, runs_.end(), [&](const ShapedRun& run) {
        return IsLtr() ? run.start < last : run.start + run.length > first;
      });
  for (const ShapedRun& run : std::ranges::subrange(first_run, last_run)) {
    ShapedRun sub_run = run.SubRun(
        std::max(first, run.start) - run.start,
        std::min(last, run.start + run.length) - run.start, direction_);
    const bool may_merge = std::exchange(should_merge, false);
    if (sub_run.glyphs.empty()) {
      continue;
    }
    sub_run.start += index_diff;
    target.width_ += sub_run.width;
    if (!may_merge || !target.runs_.back().CanMerge(sub_run)) {
      target.runs_.push_back(std::move(sub_run));
      continue;
    }
    ShapedRun& merged = target.runs_.back();
    for (ShapedGlyph& glyph : sub_run.glyphs) {
      glyph.character_index += sub_run.start - merged.start;
    }
    if (!merged.offsets.empty() || !sub_run.offsets.empty()) {
      merged.offsets.resize(merged.glyphs.size());
      sub_run.offsets.resize(sub_run.glyphs.size());
      merged.offsets.insert(
          IsLtr() ? merged.offsets.end() : merged.offsets.begin(),
          sub_run.offsets.begin(), sub_run.offsets.end());
    }
    merged.glyphs.insert(IsLtr() ? merged.glyphs.end() : merged.glyphs.begin(),
                         sub_run.glyphs.begin(), sub_run.glyphs.end());
    merged.length += sub_run.length;
    merged.width += sub_run.width;
  }

  // Runs in RTL result are in visual order, and that new runs should be
  // prepended. Reorder appended runs.
  if (IsRtl()) {
    std::ranges::rotate(target.runs_, target.runs_.begin() +
                                          static_cast<ptrdiff_t>(size_before));
  }
}

ShapeResult ShapeResult::SubRange(uint32_t start_index,
                                  uint32_t end_index) const {
  ShapeResult sub_range(0, 0, direction_);
  CopyRange(start_index, end_index, sub_range);
  return sub_range;
}

ShapeResultBuilder::ShapeResultBuilder(uint32_t start_index,
                                       uint32_t num_characters,
                                       TextDirection direction)
    : result_(start_index, num_characters, direction) {}

ShapeResultBuilder::~ShapeResultBuilder() = default;

void ShapeResultBuilder::InsertRun(
    ShapedRun run,
    base::span<const hb_glyph_info_t> infos,
    base::span<const hb_glyph_position_t> positions) {
  CHECK_EQ(infos.size(), positions.size());
  // HarfBuzz returns result in visual order, no need to flip for RTL.
  run.glyphs.reserve(infos.size());
  const bool is_horizontal_run = run.IsHorizontal();
  for (size_t i = 0; i < infos.size(); ++i) {
    CHECK_GE(infos[i].cluster, run.start);
    const uint32_t character_index = infos[i].cluster - run.start;
    CHECK_LT(character_index, run.length);
    run.glyphs.push_back(
        {.glyph = static_cast<Glyph>(infos[i].codepoint),
         .is_safe_to_break_before = IsSafeToBreakBefore(infos, i, Direction()),
         .character_index = character_index,
         // One out of x_advance and y_advance is zero, depending on
         // whether the buffer direction is horizontal or vertical. Blink
         // negates the latter as a LayoutUnit, which saturates as this does.
         .advance = is_horizontal_run ? positions[i].x_advance
                                      : (-base::ClampedNumeric<int32_t>(
                                             positions[i].y_advance))
                                            .RawValue()});
  }
  for (size_t i = 0; i < positions.size(); ++i) {
    // HarfBuzz counts upwards.
    if (positions[i].x_offset || positions[i].y_offset) [[unlikely]] {
      run.AddOffsetAt(i, gfx::Vector2dF(ToFloat(positions[i].x_offset),
                                        -ToFloat(positions[i].y_offset)));
    }
  }
  run.width = ToFloat(std::max<int64_t>(SumAdvances(run.glyphs), 0));
  // As in Blink, the sum of floats is in the order of the calls.
  result_.width_ += run.width;
  const uint32_t start = run.start;
  runs_.emplace(start, std::move(run));
}

void ShapeResultBuilder::AddUnsafeToBreak(base::span<const uint32_t> indices) {
  if (indices.empty()) {
    return;
  }
  auto it = runs_.upper_bound(indices.front());
  if (it != runs_.begin()) {
    --it;
  }
  for (; it != runs_.end() && it->first <= indices.back(); ++it) {
    ShapedRun& run = it->second;
    for (ShapedGlyph& glyph : run.glyphs) {
      if (std::ranges::binary_search(indices,
                                     run.start + glyph.character_index)) {
        glyph.is_safe_to_break_before = false;
      }
    }
  }
}

ShapeResult ShapeResultBuilder::Build() && {
  result_.runs_.reserve(runs_.size());
  for (auto& [start, run] : runs_) {
    result_.runs_.push_back(std::move(run));
  }
  // The result's runs are in visual order.
  if (result_.IsRtl()) {
    std::ranges::reverse(result_.runs_);
  }
  return std::move(result_);
}

}  // namespace mitto::fonts
