// Copyright (C) 2006 Apple Computer, Inc.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
// 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
//     its contributors may be used to endorse or promote products derived
//     from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_list.cc

#include "mitto/fonts/font_fallback_list.h"

#include <algorithm>
#include <utility>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/check_op.h"
#include "mitto/fonts/character.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/fonts/segmented_font_data.h"
#include "mitto/fonts/simple_font_data.h"

namespace mitto::fonts {

namespace {

constexpr uint32_t kDigitZero = '0';
constexpr uint32_t kCjkWater = 0x6C34;

}  // namespace

FontFallbackList::FontFallbackList(FontCache& cache,
                                   const FontDescription& description,
                                   scoped_refptr<FontSelector> selector)
    : cache_(cache), description_(description), selector_(std::move(selector)) {
  if (selector_) {
    selector_->lists_.Append(this);
  }
}

FontFallbackList::~FontFallbackList() {
  if (selector_) {
    RemoveFromList();
  }
}

const FontData* FontFallbackList::FontDataAt(size_t index) {
  if (index < fonts_.size()) {
    return fonts_[index].get();
  }
  // Make sure we're not passing in some crazy value here.
  CHECK_EQ(index, fonts_.size());
  if (all_families_scanned_) {
    return nullptr;
  }

  scoped_refptr<const FontData> font = GetFontData();
  has_loading_fallback_ |= font->IsLoadingFallback();
  has_custom_font_ |= font->IsCustomFont();
  return fonts_.emplace_back(std::move(font)).get();
}

bool FontFallbackList::ShouldSkipDrawing() const {
  DCHECK(IsValid());
  return has_loading_fallback_ &&
         std::ranges::any_of(fonts_, [](const auto& font) {
           return font->ShouldSkipDrawing();
         });
}

uint32_t FontFallbackList::FrameWithoutWait(uint32_t frame) const {
  DCHECK(IsValid());
  // Until none of them moves it on.
  for (uint32_t last = 0; last != frame;) {
    last = frame;
    for (const auto& font : fonts_) {
      frame = font->FrameWithoutWait(frame);
    }
  }
  return frame;
}

const SimpleFontData& FontFallbackList::PrimaryFontWithSpace() {
  if (!primary_font_with_space_) {
    primary_font_with_space_ = &DeterminePrimarySimpleFontData(kSpace);
  }
  return *primary_font_with_space_;
}

const SimpleFontData& FontFallbackList::PrimaryFontWithDigitZero() {
  if (!primary_font_with_digit_zero_) {
    primary_font_with_digit_zero_ = &DeterminePrimarySimpleFontData(kDigitZero);
  }
  return *primary_font_with_digit_zero_;
}

const SimpleFontData& FontFallbackList::PrimaryFontWithCjkWater() {
  if (!primary_font_with_cjk_water_) {
    primary_font_with_cjk_water_ = &DeterminePrimarySimpleFontData(kCjkWater);
  }
  return *primary_font_with_cjk_water_;
}

const SimpleFontData& FontFallbackList::PrimaryFontForTabSize() {
  if (!primary_font_for_tab_size_) {
    primary_font_for_tab_size_ =
        &DeterminePrimarySimpleFontData(kSpace, /*should_contain_glyph=*/true);
  }
  return *primary_font_for_tab_size_;
}

void FontFallbackList::WillUseFontData(std::u16string_view text) {
  if (!selector_ || description_->families.empty()) {
    return;
  }
  const FontFamily& family = description_->families.front();
  if (family.is_generic || family.name.empty()) {
    return;
  }
  const base::AutoReset<bool> asked(&selector_->is_asked_, true);
  selector_->WillUseFontData(*description_, family.name, text);
}

void FontFallbackList::BeginLoadIfNeeded(const SimpleFontData& font) {
  const CustomFontData* const custom_font_data = font.GetCustomFontData();
  if (!custom_font_data) {
    return;
  }
  // Only the selector gives such a font.
  CHECK(selector_);
  const base::AutoReset<bool> asked(&selector_->is_asked_, true);
  custom_font_data->BeginLoadIfNeeded();
}

scoped_refptr<const FontData> FontFallbackList::GetFontData() {
  while (family_index_ < description_->families.size()) {
    const FontFamily& family = description_->families[family_index_++];
    if (selector_ && !family.is_generic) {
      const base::AutoReset<bool> asked(&selector_->is_asked_, true);
      if (auto faces = selector_->GetFontData(*description_, family.name)) {
        return faces;
      }
    }
    if (auto font = cache_->GetFontData(*description_, family)) {
      return font;
    }
  }
  all_families_scanned_ = true;

  // Try the user's preferred standard font.
  if (auto standard = cache_->GetFontData(
          *description_,
          FontFamily{u"-webkit-standard", /*is_generic=*/true})) {
    return standard;
  }
  // Still no result. Hand back our last resort fallback font.
  return cache_->GetLastResortFallbackFont(*description_);
}

const SimpleFontData& FontFallbackList::DeterminePrimarySimpleFontData(
    uint32_t lookup_character,
    bool should_contain_glyph) {
  bool should_load_custom_font = true;

  for (size_t index = 0;; ++index) {
    const FontData* const font_data = FontDataAt(index);
    if (!font_data) {
      // All fonts are custom fonts and are loading. Return the first FontData.
      return FontDataAt(0)->FontDataForCharacter(lookup_character);
    }

    const SegmentedFontData* const segmented = font_data->AsSegmented();
    if (segmented && !segmented->ContainsCharacter(lookup_character)) {
      continue;
    }

    const SimpleFontData& font_data_for_space =
        font_data->FontDataForCharacter(lookup_character);
    if (should_contain_glyph &&
        !font_data_for_space.HasCharacter(lookup_character)) {
      continue;
    }

    // When a custom font is loading, we should use the correct fallback font to
    // layout the text.  Here skip the temporary font for the loading custom
    // font which may not act as the correct fallback font.
    if (!font_data_for_space.IsLoadingFallback()) {
      return font_data_for_space;
    }

    if (segmented) {
      for (size_t i = 0; i < segmented->NumFaces(); ++i) {
        const SimpleFontData& range_font_data = *segmented->FaceAt(i).font_data;
        if (!range_font_data.IsLoadingFallback()) {
          return range_font_data;
        }
      }
      if (font_data->IsLoading()) {
        should_load_custom_font = false;
      }
    }

    // Begin to load the first custom font if needed.
    if (should_load_custom_font) {
      should_load_custom_font = false;
      BeginLoadIfNeeded(font_data_for_space);
    }
  }
}

}  // namespace mitto::fonts
