// Copyright (C) 2006, 2010 Apple Inc. All rights reserved.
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
// The fonts of a style's families, one after the other.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_list.h

#ifndef MITTO_FONTS_FONT_FALLBACK_LIST_H_
#define MITTO_FONTS_FONT_FALLBACK_LIST_H_

#include <stddef.h>
#include <stdint.h>

#include <string_view>
#include <vector>

#include "base/containers/linked_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_data.h"

namespace mitto::fonts {

class FontCache;
class FontSelector;
class SimpleFontData;
struct FontDescription;

// Looks for the font of a family only when something needs it, for a page can
// see which of its faces were asked for. When the page's faces change, a font
// marks its list invalid and makes another.
class FontFallbackList : public base::LinkNode<FontFallbackList> {
 public:
  // `cache` and `description` outlive the list. `selector` is null where no
  // page has faces of its own.
  FontFallbackList(FontCache& cache,
                   const FontDescription& description,
                   scoped_refptr<FontSelector> selector);

  FontFallbackList(const FontFallbackList&) = delete;
  FontFallbackList& operator=(const FontFallbackList&) = delete;

  ~FontFallbackList();

  // The fonts of the families that the page or the Machine has, and Chrome's
  // standard font after them. Null after the last. The ones before `index` must
  // have been asked for.
  const FontData* FontDataAt(size_t index);

  // The primary font, which Blink looks for by the space: the first for the
  // character that no longer loads. The others are for the lengths and the tabs
  // that go by another character. They live as long as the list.
  const SimpleFontData& PrimaryFontWithSpace();
  const SimpleFontData& PrimaryFontWithDigitZero();
  const SimpleFontData& PrimaryFontWithCjkWater();
  const SimpleFontData& PrimaryFontForTabSize();

  // Tells the selector of `text` in this style.
  void WillUseFontData(std::u16string_view text);
  // Begins the load of a face that the selector gave, if it has not begun.
  void BeginLoadIfNeeded(const SimpleFontData& font);

  bool HasLoadingFallback() const { return has_loading_fallback_; }
  // Whether a face that is still to come leaves the text unpainted for now.
  bool ShouldSkipDrawing() const;
  // The number of the first frame from `frame` on that could paint text of
  // these fonts, as the page waited for none of them.
  uint32_t FrameWithoutWait(uint32_t frame) const;
  bool HasCustomFont() const { return has_custom_font_; }

  bool IsValid() const { return !is_invalid_; }
  void MarkInvalid() { is_invalid_ = true; }

 private:
  // The font of the first family from `family_index_` on that has one.
  scoped_refptr<const FontData> GetFontData();
  const SimpleFontData& DeterminePrimarySimpleFontData(
      uint32_t lookup_character,
      bool should_contain_glyph = false);

  const raw_ref<FontCache> cache_;
  const raw_ref<const FontDescription> description_;
  const scoped_refptr<FontSelector> selector_;
  std::vector<scoped_refptr<const FontData>> fonts_;
  // The family to look for next, and whether all of them were.
  size_t family_index_ = 0;
  bool all_families_scanned_ = false;
  bool has_loading_fallback_ = false;
  bool has_custom_font_ = false;
  bool is_invalid_ = false;
  // Those that were looked for. `fonts_` holds them.
  raw_ptr<const SimpleFontData> primary_font_with_space_ = nullptr;
  raw_ptr<const SimpleFontData> primary_font_with_digit_zero_ = nullptr;
  raw_ptr<const SimpleFontData> primary_font_with_cjk_water_ = nullptr;
  raw_ptr<const SimpleFontData> primary_font_for_tab_size_ = nullptr;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_FALLBACK_LIST_H_
