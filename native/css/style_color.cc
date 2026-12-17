// Copyright 2015 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// This file is part of the theme implementation for form controls in WebCore.
//
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Computer, Inc.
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
// Upstream: third_party/blink/renderer/core/css/style_color.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme.cc
// Upstream: third_party/blink/public/common/renderer_preferences/renderer_preferences.h

#include "mitto/css/style_color.h"

#include <stdint.h>

#include <algorithm>
#include <array>
#include <string>

#include "base/strings/string_util.h"

namespace mitto {

namespace {

constexpr uint32_t kDefaultActiveSelectionBgColor = 0xFF1967D2;
constexpr uint32_t kDefaultActiveSelectionFgColor = 0xFFFFFFFF;

// What LayoutTheme::DefaultSystemColor() gives each keyword in the light
// color scheme.
enum class SystemColorValue {
  kFixed,
  // ActiveSelectionBackgroundColor(): the default, blended with white.
  kHighlight,
};

struct SystemColor {
  std::u16string_view keyword;
  SystemColorValue kind;
  uint32_t argb;
};

// StyleColor::IsSystemColorIncludingDeprecated(): the keywords from
// activeborder to windowtext, and menu, sorted for a binary search.
constexpr auto kSystemColors = std::to_array<SystemColor>({
    // The following system colors were deprecated to default to ButtonBorder.
    {u"activeborder", SystemColorValue::kFixed, 0xFF767676},
    // The following system colors were deprecated to default to Canvas.
    // CSSActiveCaptionMapsToCanvas is on in stable.
    {u"activecaption", SystemColorValue::kFixed, 0xFFFFFFFF},
    {u"activetext", SystemColorValue::kFixed, 0xFFFF0000},
    {u"appworkspace", SystemColorValue::kFixed, 0xFFFFFFFF},
    {u"background", SystemColorValue::kFixed, 0xFFFFFFFF},
    {u"buttonborder", SystemColorValue::kFixed, 0xFF767676},
    {u"buttonface", SystemColorValue::kFixed, 0xFFEFEFEF},
    // The following system colors were deprecated to default to ButtonFace.
    {u"buttonhighlight", SystemColorValue::kFixed, 0xFFEFEFEF},
    {u"buttonshadow", SystemColorValue::kFixed, 0xFFEFEFEF},
    {u"buttontext", SystemColorValue::kFixed, 0xFF000000},
    {u"canvas", SystemColorValue::kFixed, 0xFFFFFFFF},
    {u"canvastext", SystemColorValue::kFixed, 0xFF000000},
    // The following system colors were deprecated to default to CanvasText.
    {u"captiontext", SystemColorValue::kFixed, 0xFF000000},
    {u"field", SystemColorValue::kFixed, 0xFFFFFFFF},
    {u"fieldtext", SystemColorValue::kFixed, 0xFF000000},
    {u"graytext", SystemColorValue::kFixed, 0xFF808080},
    {u"highlight", SystemColorValue::kHighlight,
     kDefaultActiveSelectionBgColor},
    // ActiveSelectionForegroundColor().
    {u"highlighttext", SystemColorValue::kFixed,
     kDefaultActiveSelectionFgColor},
    {u"inactiveborder", SystemColorValue::kFixed, 0xFF767676},
    {u"inactivecaption", SystemColorValue::kFixed, 0xFFFFFFFF},
    // The following system color was deprecated to default to GrayText.
    {u"inactivecaptiontext", SystemColorValue::kFixed, 0xFF808080},
    {u"infobackground", SystemColorValue::kFixed, 0xFFFFFFFF},
    {u"infotext", SystemColorValue::kFixed, 0xFF000000},
    {u"linktext", SystemColorValue::kFixed, 0xFF0000EE},
    {u"mark", SystemColorValue::kFixed, 0xFFFFFF00},
    {u"marktext", SystemColorValue::kFixed, 0xFF000000},
    {u"menu", SystemColorValue::kFixed, 0xFFFFFFFF},
    {u"menutext", SystemColorValue::kFixed, 0xFF000000},
    {u"scrollbar", SystemColorValue::kFixed, 0xFFFFFFFF},
    // ActiveListBoxSelectionBackgroundColor() and its foreground, which are
    // the selection's own in the light color scheme.
    {u"selecteditem", SystemColorValue::kFixed, kDefaultActiveSelectionBgColor},
    {u"selecteditemtext", SystemColorValue::kFixed,
     kDefaultActiveSelectionFgColor},
    {u"threeddarkshadow", SystemColorValue::kFixed, 0xFF767676},
    {u"threedface", SystemColorValue::kFixed, 0xFFEFEFEF},
    {u"threedhighlight", SystemColorValue::kFixed, 0xFF767676},
    {u"threedlightshadow", SystemColorValue::kFixed, 0xFF767676},
    {u"threedshadow", SystemColorValue::kFixed, 0xFF767676},
    {u"visitedtext", SystemColorValue::kFixed, 0xFF551A8B},
    {u"window", SystemColorValue::kFixed, 0xFFFFFFFF},
    {u"windowframe", SystemColorValue::kFixed, 0xFF767676},
    {u"windowtext", SystemColorValue::kFixed, 0xFF000000},
});

static_assert(std::ranges::is_sorted(kSystemColors, {}, &SystemColor::keyword));

}  // namespace

bool IsColorKeyword(CssValueId id) {
  // The order of Blink's css_value_keywords.json5.
  return (id >= CssValueId::kAqua &&
          id <= CssValueId::kInternalCurrentSearchTextColor) ||
         (id >= CssValueId::kAliceblue && id <= CssValueId::kYellowgreen) ||
         id == CssValueId::kMenu;
}

bool IsSystemColor(CssValueId id) {
  switch (id) {
    case CssValueId::kAccentcolor:
    case CssValueId::kAccentcolortext:
    case CssValueId::kActivetext:
    case CssValueId::kButtonborder:
    case CssValueId::kButtonface:
    case CssValueId::kButtontext:
    case CssValueId::kCanvas:
    case CssValueId::kCanvastext:
    case CssValueId::kField:
    case CssValueId::kFieldtext:
    case CssValueId::kGraytext:
    case CssValueId::kHighlight:
    case CssValueId::kHighlighttext:
    case CssValueId::kInternalGrammarErrorColor:
    case CssValueId::kInternalSpellingErrorColor:
    case CssValueId::kInternalSearchColor:
    case CssValueId::kInternalSearchTextColor:
    case CssValueId::kInternalCurrentSearchColor:
    case CssValueId::kInternalCurrentSearchTextColor:
    case CssValueId::kLinktext:
    case CssValueId::kMark:
    case CssValueId::kMarktext:
    case CssValueId::kSelecteditem:
    case CssValueId::kSelecteditemtext:
    case CssValueId::kVisitedtext:
      return true;
    default:
      // The deprecated ones.
      return (id >= CssValueId::kActiveborder &&
              id <= CssValueId::kWindowtext) ||
             id == CssValueId::kMenu;
  }
}

std::optional<Color> DefaultSystemColor(std::u16string_view keyword) {
  // CssValueKeywordID(): the whole string, in any ASCII case.
  const std::u16string lower = base::ToLowerASCII(keyword);
  const auto found = std::ranges::lower_bound(
      kSystemColors, std::u16string_view(lower), {},
      [](const SystemColor& color) { return color.keyword; });
  if (found == kSystemColors.end() || found->keyword != lower) {
    return std::nullopt;
  }
  const Color color = Color::FromRGBA32(found->argb);
  switch (found->kind) {
    case SystemColorValue::kFixed:
      return color;
    case SystemColorValue::kHighlight:
      return color.BlendWithWhite();
  }
}

}  // namespace mitto
