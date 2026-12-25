// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/fonts/shaping/han_kerning.h
// Upstream: third_party/blink/renderer/platform/text/character.h
// Upstream: third_party/blink/renderer/platform/text/han_kerning_char_type.h

#ifndef MITTO_FONTS_HAN_KERNING_H_
#define MITTO_FONTS_HAN_KERNING_H_

// clang-format off
#include <hb.h>
// clang-format on
#include <stdint.h>

#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/span.h"
namespace mitto::fonts {

class LayoutLocale;
class MachineFace;
class SimpleFontData;

// Character types for the `HanKerning` class.
//
// https://drafts.csswg.org/css-text-4/#text-spacing-classes
enum class HanKerningCharType : uint8_t {
  kOther,
  kOpen,
  kClose,
  kMiddle,

  // Unicode General Category `Ps` and `Pe` that are not fullwidth. They are not
  // in the "Text Spacing Character Classes", but the "Fullwidth Punctuation
  // Collapsing" has them.
  // https://drafts.csswg.org/css-text-4/#fullwidth-collapsing
  kOpenNarrow,
  kCloseNarrow,

  // Following types depend on fonts. `HanKerning` can resolve them to types
  // above.
  kDot,
  kColon,
  kSemicolon,
  kOpenQuote,
  kCloseQuote,

  // This value is used only during the computation.
  kInvalid,
};

HanKerningCharType GetHanKerningCharType(char16_t character);

// Check the `HanKerningCharType` of a character without knowing the font.
// It depends on fonts, so it may not be `kOpen` or `kClose` even when this
// function returns `true`.
bool MaybeHanKerningOpen(char16_t character);
bool MaybeHanKerningClose(char16_t character);
bool MaybeHanKerningMiddle(char16_t character);

// The behavior of the CSS `text-spacing-trim` property: next to other
// punctuation, full-width punctuation takes half of its width, unless the
// property says `space-all`. A font has the half widths in its `halt` feature,
// and those of upright vertical text in `vhal`.
//
// https://drafts.csswg.org/css-text-4/#text-spacing-trim-property
class HanKerning {
 public:
  using CharType = HanKerningCharType;

  // What a font's punctuation looks like.
  struct FontData {
    FontData() = default;
    // Of the numbers of a Machine's face, or of the glyphs that a loaded one
    // has for text in `locale`, at the font's size.
    FontData(const SimpleFontData& font,
             const LayoutLocale& locale,
             bool is_horizontal);

    // True if this font has `halt` (or `vhal` if vertical).
    bool has_alternate_spacing = false;
    // True if this font has `chws` (or `vchw` if vertical), with which it trims
    // by itself.
    bool has_contextual_spacing = false;

    // True if quote characters are fullwdith. In a common convention, they are
    // proportional (Latin) in Japanese, but fullwidth in Chinese.
    bool is_quote_fullwidth = false;

    CharType type_for_dot = CharType::kOther;
    CharType type_for_colon = CharType::kOther;
    CharType type_for_semicolon = CharType::kOther;

   private:
    void ReadNumbers(const MachineFace& face, bool is_horizontal);
    void MeasureGlyphs(const SimpleFontData& font,
                       const LayoutLocale& locale,
                       bool is_horizontal);
  };

  // For the part of `text` from `start` to `end`, which has one script. `text`
  // outlives this.
  HanKerning(std::u16string_view text, uint32_t start, uint32_t end);

  HanKerning(const HanKerning&) = delete;
  HanKerning& operator=(const HanKerning&) = delete;

  ~HanKerning();

  // The type that a character has in a font.
  static CharType GetCharType(char16_t character, const FontData& font_data);

  // Whether a character gives up half of its width after `last_type`, and one
  // of `last_type` before `type`.
  static bool ShouldKern(CharType type, CharType last_type);
  static bool ShouldKernLast(CharType type, CharType last_type);

  bool MayApply() const { return may_apply_; }

  struct Options {
    // False for upright vertical text. What is turned on its side in vertical
    // text is horizontal.
    bool is_horizontal = true;
    // Whether the text starts a line, whose first character has none before it.
    bool is_line_start = false;
    // Whether the first and the last character give up half of their width at
    // the edges of a line.
    bool apply_start = false;
    bool apply_end = false;
  };

  // Adds the places of the characters from `start` to `end` that `halt` or
  // `vhal` narrows in `font`, for text in `locale`. False if the font trims
  // nothing, or if `features` turn on one that excludes these, such as the
  // `hwid` of a width variant.
  bool AppendIndices(uint32_t start,
                     uint32_t end,
                     const SimpleFontData& font,
                     const LayoutLocale& locale,
                     base::span<const hb_feature_t> features,
                     Options options,
                     std::vector<uint32_t>& indices);

  // The characters before which a cut would change what was narrowed, of all
  // the calls since the last one of this.
  std::vector<uint32_t> TakeUnsafeToBreakBefore() {
    return std::exchange(unsafe_to_break_before_, {});
  }

  // Keeps what the last font made of its characters, for the other fonts that
  // the rest of the text goes to.
  void PrepareFallback();

 private:
  enum class Priority : uint8_t { kText, kCache };

  CharType GetCharTypeAt(uint32_t index,
                         const FontData& font_data,
                         Priority priority = Priority::kText);

  // What `PrepareFallback()` kept of the character at `index` of the text.
  CharType& KeptType(uint32_t index) {
    return char_types_[index - first_kept_];
  }

  const std::u16string_view text_;
  // Blink keeps the types of the whole text. Only those of the part and of the
  // characters next to it are asked for.
  const uint32_t first_kept_;
  const uint32_t kept_count_;
  const bool may_apply_;
  bool is_start_prev_used_ = false;
  bool is_end_next_used_ = false;
  uint32_t last_start_ = 0;
  uint32_t last_end_ = 0;
  FontData last_font_data_;
  std::vector<CharType> char_types_;
  std::vector<uint32_t> unsafe_to_break_before_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_HAN_KERNING_H_
