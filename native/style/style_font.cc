// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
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
// Copyright (C) 2007 Nicholas Shanks <contact@nickshanks.com>
// Copyright (C) 2008 Apple Inc. All rights reserved.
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
// Copyright 2019 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2009 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2017 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/style/style_font.h"

#include <utility>

#include "base/check.h"
#include "base/memory/values_equivalent.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_value.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/style/calculation_expression_node.h"
#include "mitto/style/length_functions.h"

namespace mitto {

namespace {

float SpacingInPixels(const Length& spacing, float computed_size) {
  if (spacing.IsFixed()) {
    return spacing.Pixels();
  }
  if (spacing.IsPercent()) {
    return spacing.Percent() / 100 * computed_size;
  }
  if (spacing.IsCalculated()) {
    return spacing.NonNanCalculatedValue(TruncateToLayoutUnit(computed_size),
                                         {});
  }
  NOTREACHED();
}

}  // namespace

StyleFontDescription::ComputedValue::ComputedValue() = default;
StyleFontDescription::ComputedValue::ComputedValue(
    scoped_refptr<const CssValue> value)
    : value_(std::move(value)) {}
StyleFontDescription::ComputedValue::ComputedValue(const ComputedValue& other) =
    default;
StyleFontDescription::ComputedValue::ComputedValue(ComputedValue&& other) =
    default;
StyleFontDescription::ComputedValue&
StyleFontDescription::ComputedValue::operator=(const ComputedValue& other) =
    default;
StyleFontDescription::ComputedValue&
StyleFontDescription::ComputedValue::operator=(ComputedValue&& other) = default;
StyleFontDescription::ComputedValue::~ComputedValue() = default;

bool StyleFontDescription::ComputedValue::operator==(
    const ComputedValue& other) const {
  return base::ValuesEquivalent(value_, other.value_);
}

StyleFontDescription::StyleFontDescription() = default;
StyleFontDescription::StyleFontDescription(const StyleFontDescription& other) =
    default;
StyleFontDescription::StyleFontDescription(StyleFontDescription&& other) =
    default;
StyleFontDescription& StyleFontDescription::operator=(
    const StyleFontDescription& other) = default;
StyleFontDescription& StyleFontDescription::operator=(
    StyleFontDescription&& other) = default;
StyleFontDescription::~StyleFontDescription() = default;

bool StyleFontDescription::operator==(const StyleFontDescription& other) const =
    default;

fonts::FontDescription StyleFontDescription::ToFontDescription() const {
  fonts::FontDescription description;
  description.families = families;
  description.generic_family = generic_family;
  description.specified_size = specified_size;
  description.computed_size = computed_size;
  description.adjusted_size = adjusted_size;
  description.size_adjust = size_adjust;
  description.weight = weight.value();
  description.stretch = stretch.value();
  description.style = style.value();
  description.is_italic_keyword = style_syntax == StyleSyntax::kItalicKeyword;
  description.feature_settings = feature_settings;
  description.variation_settings = variation_settings;
  description.optical_sizing = optical_sizing;
  description.letter_spacing = LetterSpacing();
  description.word_spacing = WordSpacing();
  description.kerning = kerning;
  description.common_ligatures = variant_ligatures.common;
  description.discretionary_ligatures = variant_ligatures.discretionary;
  description.historical_ligatures = variant_ligatures.historical;
  description.contextual_ligatures = variant_ligatures.contextual;
  description.variant_numeric = variant_numeric;
  description.variant_east_asian = variant_east_asian;
  description.variant_position = variant_position;
  description.text_spacing_trim = text_spacing_trim;
  description.orientation = orientation;
  description.width_variant = width_variant;
  description.optimizes_speed = text_rendering == TextRendering::kOptimizeSpeed;
  if (locale) {
    description.locale.emplace(base::UTF16ToUTF8(*locale));
  }
  description.synthetic_bold_allowed = synthesis_weight;
  description.synthetic_italic_allowed = synthesis_style;
  description.subpixel_ascent_descent = subpixel_ascent_descent;
  return description;
}

bool StyleFontDescription::IsMonospace() const {
  return families.size() == 1 && families[0].is_generic &&
         families[0].name == u"monospace";
}

float StyleFontDescription::LetterSpacing() const {
  return SpacingInPixels(letter_spacing, computed_size);
}

float StyleFontDescription::WordSpacing() const {
  return SpacingInPixels(word_spacing, computed_size);
}

// static
scoped_refptr<const StyleFont> StyleFont::Initial() {
  static const base::NoDestructor<scoped_refptr<const StyleFont>> initial(
      base::WrapRefCounted(new StyleFont()));
  return *initial;
}

StyleFont::StyleFont() = default;

StyleFont::StyleFont(StyleFontDescription description,
                     fonts::FontCache& cache,
                     fonts::FontSelector* selector)
    : StyleFont(std::move(description), &cache, selector) {}

StyleFont::StyleFont(StyleFontDescription description,
                     fonts::FontCache* cache,
                     fonts::FontSelector* selector)
    : description_(std::move(description)),
      cache_(cache),
      selector_(selector) {}

StyleFont::~StyleFont() = default;

scoped_refptr<const StyleFont> StyleFont::WithDescription(
    StyleFontDescription description) const {
  return base::WrapRefCounted(
      new StyleFont(std::move(description), cache_.get(), selector_.get()));
}

bool StyleFont::operator==(const StyleFont& other) const {
  return cache_ == other.cache_ && selector_ == other.selector_ &&
         description_ == other.description_;
}

const fonts::Font& StyleFont::GetFont() const {
  if (!font_) {
    CHECK(cache_);
    font_ = std::make_unique<const fonts::Font>(
        *cache_, description_.ToFontDescription(), selector_.get());
  }
  return *font_;
}

}  // namespace mitto
