// Copyright (C) 2012 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result.h
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_run.h
// Upstream: third_party/blink/renderer/platform/fonts/shaping/glyph_data.h
// Upstream: third_party/blink/renderer/platform/fonts/shaping/glyph_bounds_accumulator.h
// Upstream: third_party/blink/renderer/platform/fonts/shaping/shape_result_view.h

#ifndef MITTO_FONTS_SHAPE_RESULT_H_
#define MITTO_FONTS_SHAPE_RESULT_H_

// clang-format off
#include <hb.h>
// clang-format on
#include <stddef.h>
#include <stdint.h>

#include <map>
#include <optional>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ref.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/canvas_rotation_in_vertical.h"
#include "mitto/fonts/font_face.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/text/tab_size.h"
#include "mitto/text/text_direction.h"
#include "mitto/text/text_justify.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto::fonts {

class Font;
class ShapeResultExpansion;
class ShapeResultSpacing;
class SimpleFontData;
struct ShapeResultSegment;

using text::TextDirection;

enum class AdjustMidCluster {
  // Adjust the middle of a grapheme cluster to the logical end boundary.
  kToEnd,
  // Adjust the middle of a grapheme cluster to the logical start boundary.
  kToStart
};

struct ShapedGlyph {
  Glyph glyph = kMissingGlyph;
  // Whether the text can be cut before this glyph, and each part shaped by
  // itself, without a change to either.
  bool is_safe_to_break_before = true;
  // Where the text that it stands for starts, from the start of the run.
  uint32_t character_index = 0;
  // In 1/65536 px, as HarfBuzz counts.
  int32_t advance = 0;
};

// A stretch of the text in one font. Blink also keeps where each glyph is drawn
// beside its place, which changes no width and which the Machine's fonts do not
// tell.
struct ShapedRun {
  // Whether `other` can be merged at the end of this.
  bool CanMerge(const ShapedRun& other) const;
  // The part from `from` to `to`, which has no glyph if it lies within what one
  // before it stands for.
  ShapedRun SubRun(uint32_t from, uint32_t to, TextDirection direction) const;

  // Whether the run was shaped from left to right or the other way, as
  // horizontal text is, or from top to bottom, as upright vertical text is.
  // Its width and its glyphs' advances are along the line either way.
  bool IsHorizontal() const {
    return !IsCanvasRotationInVerticalUpright(canvas_rotation);
  }
  CanvasRotationInVertical CanvasRotation() const { return canvas_rotation; }

  // Moves a glyph by `offset` from where it is drawn.
  void AddOffsetAt(size_t index, const gfx::Vector2dF& offset);

  scoped_refptr<const SimpleFontData> font;
  hb_script_t script = HB_SCRIPT_COMMON;
  CanvasRotationInVertical canvas_rotation = CanvasRotationInVertical::kRegular;
  // Where its text starts, and its length, in UTF-16 code units.
  uint32_t start = 0;
  uint32_t length = 0;
  // In pixels.
  float width = 0;
  // From left to right. In right-to-left text, the last is thus the first that
  // is read.
  std::vector<ShapedGlyph> glyphs;
  // How far from its place in the line each glyph is drawn, to the right and
  // downwards in pixels, or empty if each is drawn at its place.
  std::vector<gfx::Vector2dF> offsets;
};

// The space that `text-autospace` adds before the character at an index, in
// pixels.
struct OffsetWithSpacing {
  uint32_t offset = 0;
  float spacing = 0;
};

// Text as glyphs with their widths. An offset is in UTF-16 code units, from the
// start of the result if nothing else is said; an index is one into the whole
// text that was shaped. Layout's units are of 1/64 px.
class ShapeResult {
 public:
  // Of the text from `start_index` on, which has no glyphs yet.
  ShapeResult(uint32_t start_index,
              uint32_t num_characters,
              TextDirection direction);
  ShapeResult(const ShapeResult&);
  ShapeResult& operator=(const ShapeResult&);
  ShapeResult(ShapeResult&&);
  ShapeResult& operator=(ShapeResult&&);
  ~ShapeResult();

  // Joins parts of shaped texts of one direction, in the order in which they
  // are read, to one that starts where the first does. Blink has a class for
  // these, ShapeResultView, which points at the parts that a line takes from
  // its paragraph's glyphs; here a line has its own.
  //
  // The characters are numbered from the left: as in Blink, those of the last
  // part of a right-to-left text come first.
  static ShapeResult Concatenate(base::span<const ShapeResultSegment> segments);

  // The glyphs of `length` tabs from `start_index` on, the first of which
  // starts `position` pixels into its line.
  static ShapeResult CreateForTabulationCharacters(const Font& font,
                                                   TextDirection direction,
                                                   const text::TabSize& size,
                                                   float position,
                                                   uint32_t start_index,
                                                   uint32_t length);
  // `length` spaces from `start_index` on, the first of which from the left
  // takes all of `width`.
  static ShapeResult CreateForSpaces(const Font& font,
                                     TextDirection direction,
                                     uint32_t start_index,
                                     uint32_t length,
                                     float width);

  uint32_t StartIndex() const { return start_index_; }
  uint32_t EndIndex() const { return start_index_ + num_characters_; }
  uint32_t NumCharacters() const { return num_characters_; }
  TextDirection Direction() const { return direction_; }
  bool IsLtr() const { return direction_ == TextDirection::kLtr; }
  bool IsRtl() const { return direction_ == TextDirection::kRtl; }

  // From left to right.
  const std::vector<ShapedRun>& runs() const { return runs_; }

  // In pixels, as canvas's measureText() gives it, and up to the next 1/64 px,
  // as layout takes it: in pixels too, and in layout's units.
  float Width() const { return width_; }
  float SnappedWidth() const;
  int32_t LayoutWidth() const;

  // Adds `letter-spacing` and `word-spacing`, at most once. The spacing's text
  // is the whole one.
  void ApplySpacing(const ShapeResultSpacing& spacing);

  // Adds what justifies the line that this is a part of, at most once and after
  // ApplySpacing(), if at all. `text_start_offset` is what a character's index
  // in the expansion's text has more than here. Returns what went after the
  // last glyph, in 1/65536 px.
  int32_t ApplyExpansion(text::TextJustify method,
                         ShapeResultExpansion& expansion,
                         int32_t text_start_offset);

  // Adds space to the first glyph from the left, or after the last, by which
  // `ruby-align` spreads a base or an annotation, in 1/65536 px. A negative
  // one adds nothing.
  void ApplyLeadingExpansion(int32_t expansion);
  void ApplyTrailingExpansion(int32_t expansion);

  // Adds the space that `text-autospace` puts before the characters at the
  // indices, which ascend and are within this. The character before each index
  // then has auto-spacing after it, which a copy, as of a part, does not know.
  void ApplyTextAutoSpacing(
      base::span<const OffsetWithSpacing> offsets_with_spacing);
  bool HasAutoSpacingAfter(uint32_t index) const;
  bool HasAutoSpacingBefore(uint32_t index) const;
  // The part between two indices without the auto-spacing before
  // `break_index`, which a line that ends there does not have.
  ShapeResult UnapplyAutoSpacing(float spacing_width,
                                 uint32_t start_index,
                                 uint32_t break_index) const;
  // The index after `index`, if the character there, with auto-spacing after
  // it, fits before `position` without it, or `index`. `position` is from the
  // left, in layout's units, and EnsurePositionData() is to be called before.
  uint32_t AdjustOffsetForAutoSpacing(float spacing_width,
                                      uint32_t index,
                                      int32_t position) const;

  // Where the ink of the glyphs is, in pixels from the left end of the
  // baseline to the right and downwards, as Skia has it on Windows, or nullopt
  // if a glyph is of a font that does not tell it, as the Machine's do not.
  std::optional<gfx::RectF> ComputeInkBounds() const;

  // Whether the text can be cut before its first character, so that it does not
  // have to be shaped again as the start of a line.
  bool IsStartSafeToBreak() const;

  // Returns the next or previous indices respectively at which it is safe to
  // break without reshaping.
  uint32_t NextSafeToBreakOffset(uint32_t index) const;
  uint32_t PreviousSafeToBreakOffset(uint32_t index) const;

  // Returns the offset whose character is at `x`, of a ligature the first one.
  // For x <= 0 that is the left-most one, for x >= Width() the one after the
  // right-most.
  uint32_t OffsetForPosition(float x) const;
  // Returns the offset whose (origin + advance) is closest to `x`, where a
  // caret goes. `text` is the result's.
  uint32_t CaretOffsetForHitTest(float x, std::u16string_view text) const;
  // Returns the offset that fits, where `x` is the width of a line in
  // `line_direction`.
  uint32_t OffsetToFit(float x, TextDirection line_direction) const;

  // Returns the position for a given offset, relative to the left edge.
  float PositionForOffset(
      uint32_t offset,
      AdjustMidCluster adjust_mid_cluster = AdjustMidCluster::kToEnd) const;
  // Similar to `PositionForOffset` with mid-glyph (e.g., ligature) support.
  float CaretPositionForOffset(
      uint32_t offset,
      std::u16string_view text,
      AdjustMidCluster adjust_mid_cluster = AdjustMidCluster::kToEnd) const;

  // Computes what the functions below ask, which is faster than the above for
  // text that a line breaker goes through. They are not to be called before.
  void EnsurePositionData() const;
  uint32_t CachedOffsetForPosition(int32_t x) const;
  int32_t CachedPositionForOffset(uint32_t offset) const;
  // The width of the text between two indices.
  int32_t CachedWidth(uint32_t start_index, uint32_t end_index) const;
  uint32_t CachedNextSafeToBreakOffset(uint32_t index) const;
  uint32_t CachedPreviousSafeToBreakOffset(uint32_t index) const;

  // Adds the part between two indices to `target`, whose characters are then
  // numbered on from its own.
  void CopyRange(uint32_t start_index,
                 uint32_t end_index,
                 ShapeResult& target) const;
  ShapeResult SubRange(uint32_t start_index, uint32_t end_index) const;

 private:
  friend class ShapeResultBuilder;

  // `length` spaces from `start_index` on, the first of which from the left has
  // a width of its own.
  static ShapeResult OfSpaces(const SimpleFontData& font_data,
                              TextDirection direction,
                              uint32_t start_index,
                              uint32_t length,
                              float width_of_first,
                              float width_of_others);

  // What a position falls on: the characters left and right of the group of
  // glyphs there, and the group's place and width.
  struct GlyphIndexResult {
    uint32_t left_character_index = 0;
    uint32_t right_character_index = 0;
    float origin_x = 0;
    float advance = 0;
  };

  struct CharacterData {
    // In layout's units.
    int32_t x_position = 0;
    // True if this character is a cluster base. False if not.
    bool is_cluster_base = false;
    bool safe_to_break_before = false;
  };

  // The number of graphemes of a run up to each of its characters.
  using Graphemes = std::vector<uint32_t>;

  void EnsureGraphemes(std::u16string_view text) const;
  // Of the characters of a run, or 0 if EnsureGraphemes() was not called.
  uint32_t NumGraphemes(size_t run, uint32_t start, uint32_t end) const;

  uint32_t NextSafeToBreakOffset(const ShapedRun& run, uint32_t offset) const;
  uint32_t PreviousSafeToBreakOffset(const ShapedRun& run,
                                     uint32_t offset) const;
  float XPositionForOffset(size_t run,
                           uint32_t offset,
                           AdjustMidCluster adjust_mid_cluster) const;
  void CharacterIndexForXPosition(size_t run,
                                  float target_x,
                                  bool break_glyphs,
                                  GlyphIndexResult& result) const;
  GlyphIndexResult OffsetForPosition(float target_x, bool break_glyphs) const;

  // Adds one part of those that Concatenate() joins.
  void AppendSegment(const ShapeResultSegment& segment);

  // The runs' glyphs have changed.
  void Invalidate();

  template <TextDirection kDirection, typename Iterator>
  void ApplyTextAutoSpacingCore(Iterator offset_begin, Iterator offset_end);

  uint32_t start_index_;
  uint32_t num_characters_;
  TextDirection direction_;
  bool is_applied_spacing_ = false;
  bool is_applied_expansion_ = false;
  std::vector<ShapedRun> runs_;
  // Of each character from the start, whether `text-autospace` put space after
  // it, or empty if it put none. Blink keeps it with the characters' places,
  // which a copy does not take, though a move does.
  struct AutoSpacingAfter {
    AutoSpacingAfter();
    AutoSpacingAfter(const AutoSpacingAfter&);
    AutoSpacingAfter& operator=(const AutoSpacingAfter&);
    AutoSpacingAfter(AutoSpacingAfter&&);
    AutoSpacingAfter& operator=(AutoSpacingAfter&&);
    ~AutoSpacingAfter();

    std::vector<bool> flags;
  };
  AutoSpacingAfter has_auto_spacing_after_;
  // Blink sums the runs' widths, and all the advances once it has computed the
  // positions.
  mutable float width_ = 0;
  mutable std::vector<Graphemes> graphemes_;
  mutable std::vector<CharacterData> character_position_;
};

// The part of a shaped text between two indices, or as much of it as there is.
struct ShapeResultSegment {
  raw_ref<const ShapeResult> result;
  uint32_t start_index = 0;
  uint32_t end_index = 0;
};

// A shaped text that an item, and the line that takes the whole of it, have in
// common.
using SharedShapeResult =
    scoped_refptr<const base::RefCountedData<ShapeResult>>;

// Collects the runs of a text while it is shaped. Those of its fallback fonts
// come after all of the first font's, wherever in the text they are.
class ShapeResultBuilder {
 public:
  ShapeResultBuilder(uint32_t start_index,
                     uint32_t num_characters,
                     TextDirection direction);

  ShapeResultBuilder(const ShapeResultBuilder&) = delete;
  ShapeResultBuilder& operator=(const ShapeResultBuilder&) = delete;

  ~ShapeResultBuilder();

  uint32_t StartIndex() const { return result_.StartIndex(); }
  uint32_t EndIndex() const { return result_.EndIndex(); }
  TextDirection Direction() const { return result_.Direction(); }

  // Adds a run with the glyphs of HarfBuzz's buffer that stand for it.
  void InsertRun(ShapedRun run,
                 base::span<const hb_glyph_info_t> infos,
                 base::span<const hb_glyph_position_t> positions);

  // Marks the places before these characters as ones where a cut changes the
  // text. The indices ascend.
  void AddUnsafeToBreak(base::span<const uint32_t> indices);

  ShapeResult Build() &&;

 private:
  // Has the runs' width, but not the runs.
  ShapeResult result_;
  // By where they start. Blink puts each in its place among the result's, and
  // so moves those after it.
  std::multimap<uint32_t, ShapedRun> runs_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_SHAPE_RESULT_H_
