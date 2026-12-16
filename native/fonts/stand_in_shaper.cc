// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_iterator.cc
// Upstream: third_party/blink/renderer/platform/fonts/shaping/harfbuzz_face.cc
// Upstream: third_party/blink/renderer/platform/fonts/shaping/harfbuzz_shaper.cc

#include "mitto/fonts/stand_in_shaper.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_fallback_priority.h"
#include "mitto/fonts/font_fallback_win.h"
#include "mitto/fonts/han_kerning.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "third_party/icu/source/common/unicode/unorm2.h"
#include "third_party/icu/source/common/unicode/uscript.h"

namespace mitto::fonts {

namespace {

// The glyph that stands for a character that no font has, make_font_data.py's
// `MISSING_GLYPH`.
constexpr Glyph kMissingGlyph = 0xFFFFFFFF;

constexpr uint32_t kTextSelector = 0xFE0E;
constexpr uint32_t kEmojiSelector = 0xFE0F;
constexpr uint32_t kZeroWidthJoiner = 0x200D;
constexpr uint32_t kCombiningCircleBackslash = 0x20E0;
constexpr uint32_t kLineSeparator = 0x2028;
constexpr uint32_t kParagraphSeparator = 0x2029;

// What a user sees as one character, which one font draws.
struct Cluster {
  uint32_t start = 0;
  uint32_t length = 0;
  std::vector<uint32_t> characters;
  FontFallbackPriority priority = FontFallbackPriority::kText;
  UScriptCode script = USCRIPT_COMMON;
  scoped_refptr<const SimpleFontData> font;
  // Whether it is punctuation that gives up half of its width.
  bool is_trimmed = false;
};

bool HasProperty(uint32_t character, UProperty property) {
  return u_hasBinaryProperty(static_cast<UChar32>(character), property);
}

// Whether Unicode's rules for grapheme clusters keep `next` in `cluster`.
bool Continues(const Cluster& cluster, uint32_t next) {
  const uint32_t last = cluster.characters.back();
  const auto break_of = [](uint32_t character) {
    return static_cast<UGraphemeClusterBreak>(u_getIntPropertyValue(
        static_cast<UChar32>(character), UCHAR_GRAPHEME_CLUSTER_BREAK));
  };
  switch (break_of(next)) {
    case U_GCB_EXTEND:
    case U_GCB_ZWJ:
    case U_GCB_SPACING_MARK:
      return break_of(last) != U_GCB_CONTROL;
    case U_GCB_REGIONAL_INDICATOR:
      return cluster.characters.size() == 1 &&
             break_of(last) == U_GCB_REGIONAL_INDICATOR;
    case U_GCB_V:
    case U_GCB_T:
      switch (break_of(last)) {
        case U_GCB_L:
        case U_GCB_LV:
        case U_GCB_V:
          return true;
        case U_GCB_LVT:
        case U_GCB_T:
          return break_of(next) == U_GCB_T;
        default:
          return false;
      }
    default:
      return last == kZeroWidthJoiner &&
             HasProperty(next, UCHAR_EXTENDED_PICTOGRAPHIC) &&
             HasProperty(cluster.characters.front(),
                         UCHAR_EXTENDED_PICTOGRAPHIC);
  }
}

// Whether emoji-segmenter's `any_emoji` holds a character.
bool IsAnyEmoji(uint32_t character) {
  return (HasProperty(character, UCHAR_EMOJI) ||
          HasProperty(character, UCHAR_EXTENDED_PICTOGRAPHIC)) &&
         !HasProperty(character, UCHAR_EMOJI_MODIFIER) &&
         !HasProperty(character, UCHAR_REGIONAL_INDICATOR);
}

// What SymbolsIterator finds of a cluster, by emoji-segmenter's grammar: the
// longest sequence that the characters start with.
FontFallbackPriority PriorityOf(base::span<const uint32_t> characters) {
  const uint32_t first = characters.front();
  const uint32_t second = characters.size() > 1 ? characters[1] : 0;
  if (HasProperty(first, UCHAR_REGIONAL_INDICATOR)) {
    return HasProperty(second, UCHAR_REGIONAL_INDICATOR)
               ? FontFallbackPriority::kEmojiEmoji
               : FontFallbackPriority::kText;
  }
  if (!IsAnyEmoji(first)) {
    return FontFallbackPriority::kText;
  }
  for (size_t i = 1; i + 1 < characters.size(); ++i) {
    if (characters[i] == kZeroWidthJoiner && IsAnyEmoji(characters[i + 1])) {
      return FontFallbackPriority::kEmojiEmoji;
    }
  }
  if (second == kTextSelector) {
    return FontFallbackPriority::kEmojiTextWithVS;
  }
  if (second == kEmojiSelector) {
    return FontFallbackPriority::kEmojiEmojiWithVS;
  }
  return second == kCombiningCircleBackslash ||
                 HasProperty(first, UCHAR_EMOJI_PRESENTATION) ||
                 HasProperty(first, UCHAR_EMOJI_MODIFIER_BASE)
             ? FontFallbackPriority::kEmojiEmoji
             : FontFallbackPriority::kText;
}

UScriptCode ScriptOf(uint32_t character) {
  UErrorCode status = U_ZERO_ERROR;
  const UScriptCode script =
      uscript_getScript(static_cast<UChar32>(character), &status);
  if (U_FAILURE(status) || script == USCRIPT_INHERITED) {
    return USCRIPT_COMMON;
  }
  // Blink keeps Hiragana and Katakana in one run.
  return script == USCRIPT_KATAKANA ? USCRIPT_HIRAGANA : script;
}

std::vector<Cluster> SplitIntoClusters(std::u16string_view text) {
  std::vector<Cluster> clusters;
  for (size_t i = 0; i < text.size(); ++i) {
    const uint32_t start = static_cast<uint32_t>(i);
    base_icu::UChar32 character = 0;
    if (!base::ReadUnicodeCharacter(text, &i, &character)) {
      character = 0xFFFD;
    }
    if (clusters.empty() ||
        !Continues(clusters.back(), static_cast<uint32_t>(character))) {
      clusters.push_back({.start = start});
    }
    Cluster& cluster = clusters.back();
    cluster.characters.push_back(static_cast<uint32_t>(character));
    cluster.length = static_cast<uint32_t>(i) + 1 - cluster.start;
  }

  // A character that many scripts share goes with the text before it, and at
  // the start with that after it.
  UScriptCode script = USCRIPT_COMMON;
  for (Cluster& cluster : clusters) {
    cluster.priority = PriorityOf(cluster.characters);
    const UScriptCode own = ScriptOf(cluster.characters.front());
    script = own == USCRIPT_COMMON ? script : own;
    cluster.script = script;
  }
  for (auto cluster = clusters.rbegin(); cluster != clusters.rend();
       ++cluster) {
    script = cluster->script == USCRIPT_COMMON ? script : cluster->script;
    cluster->script = script;
  }
  return clusters;
}

// OpenType's tag of a script, which is ISO 15924's in lower case but for these.
std::string TagOfScript(UScriptCode script) {
  switch (script) {
    case USCRIPT_COMMON:
      return "DFLT";
    case USCRIPT_HIRAGANA:
      return "kana";
    case USCRIPT_LAO:
      return "lao ";
    case USCRIPT_YI:
      return "yi  ";
    case USCRIPT_NKO:
      return "nko ";
    case USCRIPT_VAI:
      return "vai ";
    default:
      return base::ToLowerASCII(uscript_getShortName(script));
  }
}

// Adds the glyphs that a face has for a character to `out`: its own, or those
// of the characters that Unicode takes it apart into, or of one that looks the
// same. False if it has none.
bool AddGlyphs(const FontFace& face,
               uint32_t character,
               std::vector<Glyph>& out) {
  if (const std::optional<Glyph> glyph = face.GlyphForCharacter(character)) {
    out.push_back(*glyph);
    return true;
  }
  if (character == 0x00A0 || character == 0x2011) {
    const std::optional<Glyph> glyph =
        face.GlyphForCharacter(character == 0x00A0 ? 0x0020 : 0x2010);
    if (glyph) {
      out.push_back(*glyph);
    }
    return glyph.has_value();
  }
  UErrorCode status = U_ZERO_ERROR;
  const UNormalizer2* const normalizer = unorm2_getNFCInstance(&status);
  // The longest is two characters, of two code units each.
  char16_t parts[4];
  const int32_t length = U_SUCCESS(status)
                             ? unorm2_getRawDecomposition(
                                   normalizer, static_cast<UChar32>(character),
                                   parts, std::size(parts), &status)
                             : -1;
  if (U_FAILURE(status) || length <= 0) {
    return false;
  }
  const std::u16string_view decomposed(parts, static_cast<size_t>(length));
  const size_t size = out.size();
  for (size_t i = 0; i < decomposed.size(); ++i) {
    base_icu::UChar32 part = 0;
    if (!base::ReadUnicodeCharacter(decomposed, &i, &part) ||
        !AddGlyphs(face, static_cast<uint32_t>(part), out)) {
      out.resize(size);
      return false;
    }
  }
  return true;
}

// Whether HarfBuzz draws nothing of a character, be it in the font or not:
// Unicode's Default_Ignorable_Code_Point but for the fillers of Hangul and the
// controls of shorthand, which fonts draw.
bool IsDefaultIgnorable(uint32_t character) {
  return HasProperty(character, UCHAR_DEFAULT_IGNORABLE_CODE_POINT) &&
         character != 0x115F && character != 0x1160 && character != 0x3164 &&
         character != 0xFFA0 && (character < 0x1BCA0 || character > 0x1BCA3);
}

// Whether HarfBuzz finds a ligature across such a character: not across those
// that are there to make a font choose another glyph, or none.
bool IsSkippedInLigatures(uint32_t character) {
  return character != 0x200C && character != 0x034F &&
         (character < 0x180B || character > 0x180F || character == 0x180E) &&
         (character < 0xE0020 || character > 0xE007F);
}

// Adds a cluster's glyphs in a face to `out`. False if it lacks any, which are
// `kMissingGlyph`s then.
bool GetGlyphs(const FontFace& face,
               const Cluster& cluster,
               std::vector<RunGlyph>& out) {
  const std::vector<uint32_t>& characters = cluster.characters;
  const RunGlyph blank{.is_trimmed = cluster.is_trimmed,
                       .cluster = cluster.start,
                       .cluster_length = cluster.length};
  UErrorCode status = U_ZERO_ERROR;
  const UNormalizer2* const normalizer = unorm2_getNFCInstance(&status);
  bool has_all = true;
  for (size_t i = 0; i < characters.size(); ++i) {
    uint32_t character = characters[i];
    // HarfBuzzGetNominalGlyphs() takes a font's own signs for the separators of
    // lines and paragraphs, and HarfBuzzGetGlyph() a space where it has none.
    if ((character == kLineSeparator || character == kParagraphSeparator) &&
        !face.GlyphForCharacter(character)) {
      character = ' ';
    }
    if (IsDefaultIgnorable(character)) {
      RunGlyph hidden = blank;
      hidden.glyph = face.GlyphForCharacter(character).value_or(kMissingGlyph);
      hidden.is_hidden = true;
      hidden.is_optional = IsSkippedInLigatures(character);
      out.push_back(hidden);
      continue;
    }
    // A letter and its marks are one glyph where the face has one.
    while (U_SUCCESS(status) && i + 1 < characters.size()) {
      const UChar32 composed =
          unorm2_composePair(normalizer, static_cast<UChar32>(character),
                             static_cast<UChar32>(characters[i + 1]));
      if (composed < 0 ||
          !face.GlyphForCharacter(static_cast<uint32_t>(composed))) {
        break;
      }
      character = static_cast<uint32_t>(composed);
      ++i;
    }
    std::vector<Glyph> glyphs;
    if (!AddGlyphs(face, character, glyphs)) {
      RunGlyph missing = blank;
      missing.glyph = kMissingGlyph;
      missing.advance = face.numbers().missing;
      out.push_back(missing);
      has_all = false;
    }
    for (const Glyph each : glyphs) {
      RunGlyph glyph = blank;
      glyph.glyph = each;
      glyph.advance = face.GetAdvance(each);
      glyph.is_mark = face.IsMark(each);
      out.push_back(glyph);
    }
  }
  return has_all;
}

// HarfBuzzGetGlyph() in Blink's harfbuzz_face.cc: whether a selector asks for
// an emoji in colour that the face has in black and white, or the other way
// round.
bool HasOtherPresentation(const FontFace& face,
                          base::span<const uint32_t> characters) {
  const bool is_in_color = face.index() == face.table().emoji_face();
  for (size_t i = 0; i + 1 < characters.size(); ++i) {
    if (characters[i + 1] == (is_in_color ? kTextSelector : kEmojiSelector) &&
        HasProperty(characters[i], UCHAR_EMOJI)) {
      return true;
    }
  }
  return false;
}

// Gives a font to the clusters of one script and one kind of emoji, as Blink's
// shaper does: each font draws what it can of what those before it could not.
class FontAssigner {
 public:
  FontAssigner(FontCache& cache,
               const Font& font,
               std::u16string_view text,
               base::span<Cluster> clusters)
      : cache_(cache),
        font_(font),
        han_kerning_(text,
                     clusters.front().start,
                     clusters.back().start + clusters.back().length) {
    for (Cluster& cluster : clusters) {
      pending_.push_back(&cluster);
    }
  }

  void Assign() {
    TryAll();
    // If a font had an emoji but not as its selector asks for it, and no other
    // has it so, the selectors do not count.
    if (!pending_.empty() && found_other_presentation_) {
      ignores_selectors_ = true;
      tried_.clear();
      TryAll();
    }
    // What nothing has shows the first font's missing glyph.
    for (Cluster* cluster : pending_) {
      cluster->font = font_->fonts().front();
    }
  }

 private:
  void TryAll() {
    const FontFallbackPriority priority = pending_.front()->priority;
    for (const auto& font : font_->fonts()) {
      Try(font);
    }
    if (!pending_.empty() && IsNonTextFallbackPriority(priority)) {
      Try(cache_->FallbackFontForCharacter(font_->description(),
                                           pending_.front()->characters.front(),
                                           priority));
    }
    // The system's fonts, each for a character that is left, until one has been
    // asked for twice.
    std::set<uint32_t> asked;
    while (!pending_.empty()) {
      const uint32_t hint = ChooseHint();
      if (hint == 0 || !asked.insert(hint).second ||
          !Try(cache_->FallbackFontForCharacter(font_->description(), hint,
                                                FontFallbackPriority::kText))) {
        break;
      }
    }
    if (!pending_.empty()) {
      Try(cache_->GetLastResortFallbackFont(font_->description()));
    }
  }

  // Takes `font` for the clusters that it has all the glyphs of. False if there
  // is none, or it was tried before.
  bool Try(scoped_refptr<const SimpleFontData> font) {
    if (!font || !tried_.insert(font->platform_data().key()).second) {
      return false;
    }
    const FontFace& face = font->platform_data().face();
    const std::vector<uint32_t> trimmed = FindTrimmed(*font);
    std::erase_if(pending_, [&](Cluster* cluster) {
      std::vector<RunGlyph> glyphs;
      if (!GetGlyphs(face, *cluster, glyphs)) {
        return false;
      }
      if (!ignores_selectors_ &&
          HasOtherPresentation(face, cluster->characters)) {
        found_other_presentation_ = true;
        return false;
      }
      cluster->font = font;
      cluster->is_trimmed = std::ranges::binary_search(trimmed, cluster->start);
      return true;
    });
    return true;
  }

  // The places of the characters that are left whose width `font` would halve,
  // in order. Blink gives a font each stretch of the text that is left by
  // itself.
  std::vector<uint32_t> FindTrimmed(const SimpleFontData& font) {
    std::vector<uint32_t> out;
    if (!han_kerning_.MayApply()) {
      return out;
    }
    for (size_t i = 0; i < pending_.size(); ++i) {
      const uint32_t start = pending_[i]->start;
      uint32_t end = start + pending_[i]->length;
      while (i + 1 < pending_.size() && pending_[i + 1]->start == end) {
        ++i;
        end += pending_[i]->length;
      }
      if (han_kerning_.AppendIndices(start, end, font, out)) {
        han_kerning_.PrepareFallback();
      }
    }
    return out;
  }

  // FontFallbackIterator::ChooseHintIndex(): the first of the characters that
  // are left, unless it has no script of its own and a later one seems to.
  uint32_t ChooseHint() const {
    const uint32_t first = pending_.front()->characters.front();
    if (ScriptOf(first) != USCRIPT_COMMON) {
      return first;
    }
    bool is_first = true;
    for (const Cluster* cluster : pending_) {
      for (const uint32_t character : cluster->characters) {
        if (!is_first && HasLikelyScript(static_cast<UChar32>(character))) {
          return character;
        }
        is_first = false;
      }
    }
    return first;
  }

  const raw_ref<FontCache> cache_;
  const raw_ref<const Font> font_;
  HanKerning han_kerning_;
  std::vector<Cluster*> pending_;
  std::set<FontKey> tried_;
  bool found_other_presentation_ = false;
  bool ignores_selectors_ = false;
};

ShapedRun ShapeRun(base::span<const Cluster> clusters) {
  const Cluster& first = clusters.front();
  const Cluster& last = clusters.back();
  ShapedRun out{.font = first.font,
                .start = first.start,
                .length = last.start + last.length - first.start};
  const FontPlatformData& platform_data = first.font->platform_data();
  const FontFace& face = platform_data.face();

  std::vector<RunGlyph> run;
  for (const Cluster& cluster : clusters) {
    if (face.index() == face.table().emoji_face()) {
      if (const std::optional<int32_t> advance =
              face.table().FindEmojiAdvance(cluster.characters)) {
        run.push_back({.glyph = kMissingGlyph,
                       .advance = *advance,
                       .cluster = cluster.start,
                       .cluster_length = cluster.length});
        continue;
      }
    }
    GetGlyphs(face, cluster, run);
  }
  const std::string script = TagOfScript(first.script);
  face.Substitute(run, script);

  for (const RunGlyph& glyph : run) {
    out.glyphs.push_back(
        {glyph.glyph, platform_data.GetAdvance(glyph), glyph.cluster});
  }
  for (size_t i = 0; i < run.size(); ++i) {
    if (run[i].is_trimmed) {
      out.glyphs[i].advance +=
          platform_data.ScaleAdjustment(face.GetHalfWidthChange(run[i].glyph));
    }
  }
  for (const FontFace::Adjustment& change : face.GetKerning(run, script)) {
    out.glyphs[change.index].advance +=
        platform_data.ScaleAdjustment(change.value);
  }
  return out;
}

}  // namespace

ShapeResult ShapeWithoutHarfBuzz(FontCache& cache,
                                 const Font& font,
                                 std::u16string_view text) {
  std::vector<Cluster> clusters = SplitIntoClusters(text);
  // Calls `visit` with each stretch of clusters that `are_one` holds for.
  const auto for_each_stretch = [&clusters](auto are_one, auto visit) {
    for (size_t start = 0; start < clusters.size();) {
      size_t end = start + 1;
      while (end < clusters.size() && are_one(clusters[start], clusters[end])) {
        ++end;
      }
      visit(base::span(clusters).subspan(start, end - start));
      start = end;
    }
  };

  for_each_stretch(
      [](const Cluster& first, const Cluster& next) {
        return first.script == next.script && first.priority == next.priority;
      },
      [&](base::span<Cluster> segment) {
        FontAssigner(cache, font, text, segment).Assign();
      });
  std::vector<ShapedRun> runs;
  for_each_stretch(
      [](const Cluster& first, const Cluster& next) {
        return first.script == next.script && first.priority == next.priority &&
               first.font == next.font;
      },
      [&](base::span<Cluster> run) { runs.push_back(ShapeRun(run)); });
  return ShapeResult(std::move(runs));
}

}  // namespace mitto::fonts
