// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2015 Collabora Ltd. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/resolver/font_builder.cc

#include "mitto/style/font_builder.h"

#include <algorithm>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_size_adjust.h"
#include "mitto/fonts/generic_font_family_settings.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/font_size_functions.h"

namespace mitto {

namespace {

// The keyword's size if nothing else says one.
void UpdateSpecifiedSize(StyleFontDescription& description,
                         const StyleFontDescription& parent_description,
                         bool quirks_mode) {
  if (description.specified_size == 0 && description.keyword_size != 0) {
    description.specified_size = FontSizeForKeyword(
        description.keyword_size, description.IsMonospace(), quirks_mode);
  }

  // A size follows the family to or from `monospace`, as Chrome has another
  // default size for that.
  const bool is_monospace = description.IsMonospace();
  if (description.is_absolute_size ||
      is_monospace == parent_description.IsMonospace()) {
    return;
  }
  if (description.keyword_size != 0) {
    description.specified_size =
        FontSizeForKeyword(description.keyword_size, is_monospace, quirks_mode);
    return;
  }
  constexpr float kFixedScale =
      static_cast<float>(kDefaultFixedFontSize) / kDefaultFontSize;
  if (is_monospace) {
    description.specified_size *= kFixedScale;
  } else {
    description.specified_size /= kFixedScale;
  }
}

void UpdateAdjustedSize(StyleFontDescription& description,
                        fonts::FontCache& cache,
                        fonts::FontSelector* selector) {
  if (!description.size_adjust || description.computed_size == 0) {
    return;
  }
  description.adjusted_size = description.computed_size;
  const fonts::Font font(cache, description.ToFontDescription(), selector);
  const fonts::SimpleFontData& primary_font = font.PrimaryFont();
  if (!description.size_adjust->value) {
    description.size_adjust->value =
        fonts::FontAspectValue(primary_font, description.size_adjust->metric);
  }
  if (const std::optional<float> adjusted_size =
          fonts::MetricsMultiplierAdjustedFontSize(
              primary_font, description.ToFontDescription())) {
    description.adjusted_size = *adjusted_size;
  }
}

}  // namespace

FontBuilder::Family::Family() = default;
FontBuilder::Family::Family(const Family&) = default;
FontBuilder::Family& FontBuilder::Family::operator=(const Family&) = default;
FontBuilder::Family::~Family() = default;

FontBuilder::FontBuilder(ComputedStyleBuilder& builder,
                         fonts::FontCache& cache,
                         bool quirks_mode,
                         fonts::FontSelector* selector)
    : builder_(builder),
      cache_(cache),
      selector_(selector),
      quirks_mode_(quirks_mode) {}

FontBuilder::~FontBuilder() = default;

// static
FontBuilder::Family FontBuilder::InitialFamily() {
  Family family;
  family.families.push_back(
      {.name = base::UTF8ToUTF16(fonts::StandardFontFamilyName())});
  family.generic_family = StyleFontDescription::GenericFamily::kStandard;
  return family;
}

// static
FontBuilder::Size FontBuilder::InitialSize() {
  return {.keyword = kInitialFontSizeKeyword};
}

StyleFontDescription& FontBuilder::Description() {
  if (!description_) {
    description_.emplace(builder_.GetFontDescription());
  }
  return *description_;
}

void FontBuilder::SetFamily(Family family) {
  StyleFontDescription& description = Description();
  description.families = std::move(family.families);
  description.generic_family = family.generic_family;
}

void FontBuilder::SetSize(const Size& size) {
  if (size.value < 0) {
    return;
  }
  StyleFontDescription& description = Description();
  description.keyword_size = size.keyword;
  description.specified_size = std::min(kMaximumAllowedFontSize, size.value);
  description.is_absolute_size = size.is_absolute;
}

void FontBuilder::CreateFont(const ComputedStyle& parent_style) {
  if (orientation_changed_) {
    Description().orientation = builder_.ComputeFontOrientation();
  }
  const bool changed =
      zoom_changed_ ||
      (description_ && *description_ != builder_.GetFontDescription());
  if (changed) {
    Finish(std::move(Description()), parent_style.GetFontDescription());
  }
  description_.reset();
  zoom_changed_ = false;
  orientation_changed_ = false;
}

void FontBuilder::CreateInitialFont() {
  const StyleFontDescription before = builder_.GetFontDescription();
  description_.emplace();
  description_->locale = before.locale;
  SetFamily(InitialFamily());
  SetSize(InitialSize());
  description_->orientation = builder_.ComputeFontOrientation();
  Finish(std::move(*description_), before);
  description_.reset();
  zoom_changed_ = false;
  orientation_changed_ = false;
}

void FontBuilder::SetLetterSpacing(Length spacing) {
  StyleFontDescription description = builder_.GetFontDescription();
  if (description.letter_spacing == spacing) {
    return;
  }
  description.letter_spacing = std::move(spacing);
  builder_.SetFont(base::MakeRefCounted<const StyleFont>(std::move(description),
                                                         cache_, selector_));
}

void FontBuilder::SetWordSpacing(Length spacing) {
  StyleFontDescription description = builder_.GetFontDescription();
  if (description.word_spacing == spacing) {
    return;
  }
  description.word_spacing = std::move(spacing);
  builder_.SetFont(base::MakeRefCounted<const StyleFont>(std::move(description),
                                                         cache_, selector_));
}

void FontBuilder::Finish(StyleFontDescription description,
                         const StyleFontDescription& parent_description) {
  UpdateSpecifiedSize(description, parent_description, quirks_mode_);
  description.computed_size =
      ComputedFontSize(description.specified_size, builder_.EffectiveZoom(),
                       description.is_absolute_size);
  UpdateAdjustedSize(description, cache_, selector_);
  builder_.SetFont(base::MakeRefCounted<const StyleFont>(std::move(description),
                                                         cache_, selector_));
}

}  // namespace mitto
