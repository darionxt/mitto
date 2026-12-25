// Copyright 2023 The Chromium Authors
// Copyright 2016 The Chromium Authors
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
// Upstream: third_party/blink/renderer/platform/fonts/shaping/han_kerning.cc
// Upstream: third_party/blink/renderer/platform/text/character.cc
// Upstream: third_party/blink/renderer/platform/text/character_property_data_generator.cc

#include "mitto/fonts/han_kerning.h"

#include <algorithm>
#include <initializer_list>

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/fonts/machine_face.h"
#include "mitto/fonts/simple_font_data.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto::fonts {

namespace {

using CharType = HanKerningCharType;

// https://learn.microsoft.com/en-us/typography/opentype/spec/features_ae#chws
// https://learn.microsoft.com/en-us/typography/opentype/spec/features_uz#vchw
constexpr hb_tag_t kExclusiveFeatures[] = {
    HB_TAG('h', 'a', 'l', 't'), HB_TAG('h', 'w', 'i', 'd'),
    HB_TAG('p', 'a', 'l', 't'), HB_TAG('p', 'w', 'i', 'd'),
    HB_TAG('q', 'w', 'i', 'd'), HB_TAG('t', 'w', 'i', 'd'),
    HB_TAG('v', 'a', 'l', 't'), HB_TAG('v', 'h', 'a', 'l'),
    HB_TAG('v', 'p', 'a', 'l'),
};

bool IsExclusiveFeature(hb_tag_t tag) {
  return std::ranges::contains(kExclusiveFeatures, tag);
}

// Check if the character may be `kOpen` or `kClose` only by ranges, without
// getting the Unicode property.
bool MaybeHanKerningOpenOrCloseFast(char16_t character) {
  return (character >= 0x2018 && character <= 0x301F) ||
         (character >= 0xFF08 && character <= 0xFF60);
}

bool MayApplyTo(std::u16string_view text) {
  return std::ranges::any_of(text, MaybeHanKerningOpenOrCloseFast);
}

}  // namespace

bool HanKerning::ShouldKern(CharType type, CharType last_type) {
  return type == CharType::kOpen &&
         (last_type == CharType::kOpen || last_type == CharType::kMiddle ||
          last_type == CharType::kClose || last_type == CharType::kOpenNarrow);
}

bool HanKerning::ShouldKernLast(CharType type, CharType last_type) {
  return last_type == CharType::kClose &&
         (type == CharType::kClose || type == CharType::kMiddle ||
          type == CharType::kCloseNarrow);
}

HanKerning::CharType HanKerning::GetCharType(char16_t character,
                                             const FontData& font_data) {
  const CharType type = GetHanKerningCharType(character);
  switch (type) {
    case CharType::kOther:
    case CharType::kOpen:
    case CharType::kClose:
    case CharType::kMiddle:
    case CharType::kOpenNarrow:
    case CharType::kCloseNarrow:
    case CharType::kInvalid:
      return type;
    case CharType::kDot:
      return font_data.type_for_dot;
    case CharType::kColon:
      return font_data.type_for_colon;
    case CharType::kSemicolon:
      return font_data.type_for_semicolon;
    case CharType::kOpenQuote:
      return font_data.is_quote_fullwidth ? CharType::kOpen
                                          : CharType::kOpenNarrow;
    case CharType::kCloseQuote:
      return font_data.is_quote_fullwidth ? CharType::kClose
                                          : CharType::kCloseNarrow;
  }
  NOTREACHED();
}

HanKerningCharType GetHanKerningCharType(char16_t character) {
  // https://drafts.csswg.org/css-text-4/#text-spacing-classes
  switch (character) {
    case 0x2018:  // LEFT SINGLE QUOTATION MARK
    case 0x201C:  // LEFT DOUBLE QUOTATION MARK
      return CharType::kOpenQuote;
    case 0x2019:  // RIGHT SINGLE QUOTATION MARK
    case 0x201D:  // RIGHT DOUBLE QUOTATION MARK
      return CharType::kCloseQuote;
    case 0x3000:  // IDEOGRAPHIC SPACE
    case 0x00B7:  // MIDDLE DOT
    case 0x2027:  // HYPHENATION POINT
    case 0x30FB:  // KATAKANA MIDDLE DOT
      return CharType::kMiddle;
    case 0x3001:  // IDEOGRAPHIC COMMA
    case 0x3002:  // IDEOGRAPHIC FULL STOP
    case 0xFF0C:  // FULLWIDTH COMMA
    case 0xFF0E:  // FULLWIDTH FULL STOP
      return CharType::kDot;
    case 0xFF1A:  // FULLWIDTH COLON
      return CharType::kColon;
    case 0xFF1B:  // FULLWIDTH SEMICOLON
      return CharType::kSemicolon;
    default:
      break;
  }
  const int8_t category = u_charType(character);
  if (category != U_START_PUNCTUATION && category != U_END_PUNCTUATION) {
    return CharType::kOther;
  }
  const bool is_fullwidth =
      ublock_getCode(character) == UBLOCK_CJK_SYMBOLS_AND_PUNCTUATION ||
      u_getIntPropertyValue(character, UCHAR_EAST_ASIAN_WIDTH) ==
          U_EA_FULLWIDTH;
  if (category == U_START_PUNCTUATION) {
    return is_fullwidth ? CharType::kOpen : CharType::kOpenNarrow;
  }
  return is_fullwidth ? CharType::kClose : CharType::kCloseNarrow;
}

bool MaybeHanKerningOpen(char16_t character) {
  const CharType type = GetHanKerningCharType(character);
  return type == CharType::kOpen || type == CharType::kOpenQuote;
}

bool MaybeHanKerningClose(char16_t character) {
  const CharType type = GetHanKerningCharType(character);
  return type == CharType::kClose || type == CharType::kCloseQuote;
}

bool MaybeHanKerningMiddle(char16_t character) {
  return GetHanKerningCharType(character) == CharType::kMiddle;
}

HanKerning::HanKerning(std::u16string_view text, uint32_t start, uint32_t end)
    : text_(text),
      first_kept_(start == 0 ? 0 : start - 1),
      kept_count_(std::min(static_cast<uint32_t>(text.size()), end + 1) -
                  first_kept_),
      may_apply_(MayApplyTo(text.substr(start, end - start))) {}

HanKerning::~HanKerning() = default;

HanKerning::CharType HanKerning::GetCharTypeAt(uint32_t index,
                                               const FontData& font_data,
                                               Priority priority) {
  if (char_types_.empty()) {
    return GetCharType(text_[index], font_data);
  }
  CharType& type = KeptType(index);
  if (priority == Priority::kText || type == CharType::kInvalid) {
    type = GetCharType(text_[index], font_data);
  }
  return type;
}

// Compute kerning.
// See Fullwidth Punctuation Collapsing:
// https://drafts.csswg.org/css-text-4/#fullwidth-collapsing
bool HanKerning::AppendIndices(uint32_t start,
                               uint32_t end,
                               const SimpleFontData& font,
                               base::span<const hb_feature_t> features,
                               Options options,
                               std::vector<uint32_t>& indices) {
  DCHECK_GT(end, start);
  if (!MayApplyTo(text_.substr(start, end - start))) {
    return false;
  }
  const FontData& font_data = font.HanKerningData(options.is_horizontal);
  if (!font_data.has_alternate_spacing) {
    return false;
  }
  for (const hb_feature_t& feature : features) {
    if (feature.value && IsExclusiveFeature(feature.tag)) [[unlikely]] {
      return false;
    }
  }

  last_start_ = start;
  last_end_ = end;
  is_start_prev_used_ = false;
  is_end_next_used_ = false;
  last_font_data_ = font_data;

  // Compute for the first character.
  CharType last_type = CharType::kOther;
  if (options.apply_start) {
    indices.push_back(start);
    unsafe_to_break_before_.push_back(start);
    last_type = GetCharTypeAt(start, font_data);
  } else if (start > 0 && !options.is_line_start) {
    is_start_prev_used_ = true;
    last_type = GetCharTypeAt(start - 1, font_data, Priority::kCache);
    const CharType type = GetCharTypeAt(start, font_data);
    if (ShouldKern(type, last_type)) {
      indices.push_back(start);
      unsafe_to_break_before_.push_back(start);
    }
    last_type = type;
  } else {
    last_type = GetCharTypeAt(start, font_data);
  }

  if (font_data.has_contextual_spacing) {
    // The `chws`/`vchw` features can handle characters in a run.
    // Compute the end edge if there are following runs.
    if (options.apply_end) {
      indices.push_back(end - 1);
    } else if (end < text_.size()) {
      if (end - 1 > start) {
        last_type = GetCharType(text_[end - 1], font_data);
      }
      is_end_next_used_ = true;
      if (ShouldKernLast(GetCharType(text_[end], font_data), last_type)) {
        indices.push_back(end - 1);
      }
    }
    return true;
  }

  // Compute for characters in the middle.
  for (uint32_t i = start + 1; i < end; ++i) {
    const CharType type = GetCharTypeAt(i, font_data);
    if (ShouldKernLast(type, last_type)) {
      indices.push_back(i - 1);
      unsafe_to_break_before_.push_back(i);
    } else if (ShouldKern(type, last_type)) {
      indices.push_back(i);
      unsafe_to_break_before_.push_back(i);
    }
    last_type = type;
  }

  // Compute for the last character.
  if (options.apply_end) {
    indices.push_back(end - 1);
  } else if (end < text_.size()) {
    is_end_next_used_ = true;
    if (ShouldKernLast(GetCharTypeAt(end, font_data, Priority::kCache),
                       last_type)) {
      indices.push_back(end - 1);
    }
  }
  return true;
}

void HanKerning::PrepareFallback() {
  if (char_types_.empty()) {
    char_types_.resize(kept_count_, CharType::kInvalid);
  }
  uint32_t start = last_start_;
  if (is_start_prev_used_ && KeptType(start - 1) == CharType::kInvalid) {
    --start;
  }
  uint32_t end = last_end_;
  if (is_end_next_used_ && KeptType(end) == CharType::kInvalid) {
    ++end;
  }
  for (uint32_t i = start; i < end; ++i) {
    KeptType(i) = GetCharType(text_[i], last_font_data_);
  }
}

HanKerning::FontData::FontData(const FontFace& face, bool is_horizontal) {
  const MachineFace* const machine = face.AsMachineFace();
  // Exclude "Yu Gothic UI" until the fonts are fixed. crbug.com/331123676
  if (!machine || !machine->has_half_widths(is_horizontal) ||
      machine->table()
          .Text(machine->numbers().postscript)
          .starts_with("YuGothicUI")) {
    return;
  }
  has_alternate_spacing = true;
  has_contextual_spacing = machine->has_contextual_half_widths(is_horizontal);

  // The glyphs' bounds tell the types, and tools/fonts/faces.py has read them.
  const auto type_of = [&](std::initializer_list<uint32_t> characters) {
    const MachineFace::Ink first =
        machine->GetInk(*characters.begin(), is_horizontal);
    const bool are_alike =
        std::ranges::all_of(characters, [&](uint32_t character) {
          return machine->GetInk(character, is_horizontal) == first;
        });
    switch (are_alike ? first : MachineFace::Ink::kOther) {
      case MachineFace::Ink::kOther:
        return CharType::kOther;
      case MachineFace::Ink::kOpen:
        return CharType::kOpen;
      case MachineFace::Ink::kMiddle:
        return CharType::kMiddle;
      case MachineFace::Ink::kClose:
        return CharType::kClose;
    }
    NOTREACHED();
  };
  type_for_dot = type_of({0x3001, 0x3002, 0xFF0C, 0xFF0E});
  type_for_colon = type_of({0xFF1A});
  type_for_semicolon = type_of({0xFF1B});
  is_quote_fullwidth = type_of({0x201C, 0x2018}) == CharType::kOpen &&
                       type_of({0x201D, 0x2019}) == CharType::kClose;
}

}  // namespace mitto::fonts
