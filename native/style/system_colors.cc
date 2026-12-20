// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// This file is part of the theme implementation for form controls in WebCore.
//
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Computer, Inc.
// Copyright (C) 2007 Apple Inc.
// Copyright (C) 2007 Alp Toker <alp@atoker.com>
// Copyright (C) 2008 Collabora Ltd.
// Copyright (C) 2008, 2009 Google Inc.
// Copyright (C) 2009 Kenneth Rohde Christiansen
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
// Copyright 2021 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/system_colors.h"

#include "base/containers/fixed_flat_map.h"
#include "base/notreached.h"

namespace mitto {

namespace {

// What AddCssSystemColorMixer() puts in a page's color provider.
struct ProvidedColors {
  RGBA32 active_text;
  RGBA32 button_face;
  RGBA32 button_text;
  RGBA32 field;
  RGBA32 field_text;
  RGBA32 gray_text;
  RGBA32 highlight;
  RGBA32 highlight_text;
  RGBA32 link_text;
  RGBA32 visited_text;
  RGBA32 window;
  RGBA32 window_text;
};

// What GetSysColor() gives with no contrast theme, which Chrome takes in the
// light color scheme alone. Read on Windows 11 26H2.
constexpr ProvidedColors kWindows11Colors = {
    .active_text = 0xFF0066CC,
    .button_face = 0xFFF0F0F0,
    .button_text = 0xFF000000,
    .field = 0xFFFFFFFF,
    .field_text = 0xFF000000,
    .gray_text = 0xFF6D6D6D,
    .highlight = 0xFF0078D4,
    .highlight_text = 0xFFFFFFFF,
    .link_text = 0xFF0066CC,
    .visited_text = 0xFF0066CC,
    .window = 0xFFFFFFFF,
    .window_text = 0xFF000000,
};

// The same on Windows 10 22H2.
constexpr ProvidedColors kWindows10Colors = [] {
  ProvidedColors colors = kWindows11Colors;
  colors.highlight = 0xFF0078D7;
  return colors;
}();

// CompleteDefaultCssSystemColorDefinition().
constexpr ProvidedColors kDarkColors = {
    .active_text = 0xFFFF0000,
    .button_face = 0xFF6B6B6B,
    .button_text = 0xFFFFFFFF,
    .field = 0xFF3B3B3B,
    .field_text = 0xFFFFFFFF,
    .gray_text = 0xFF808080,
    .highlight = 0xFF1967D2,
    .highlight_text = 0xFFFFFFFF,
    .link_text = 0xFF9E9EFF,
    .visited_text = 0xFFD0ADF0,
    .window = 0xFF121212,
    .window_text = 0xFFFFFFFF,
};

// What it gives with a contrast theme, which Chrome takes in both color
// schemes: the [Control Panel\Colors] of the theme's file, from the same
// two.
constexpr ProvidedColors kAquaticColors = {
    .active_text = 0xFF75E9FC,
    .button_face = 0xFF202020,
    .button_text = 0xFFFFFFFF,
    .field = 0xFF202020,
    .field_text = 0xFFFFFFFF,
    .gray_text = 0xFFA6A6A6,
    .highlight = 0xFF8EE3F0,
    .highlight_text = 0xFF263B50,
    .link_text = 0xFF75E9FC,
    .visited_text = 0xFF75E9FC,
    .window = 0xFF202020,
    .window_text = 0xFFFFFFFF,
};

constexpr ProvidedColors kDesertColors = {
    .active_text = 0xFF1C5E75,
    .button_face = 0xFFFFFAEF,
    .button_text = 0xFF202020,
    .field = 0xFFFFFAEF,
    .field_text = 0xFF3D3D3D,
    .gray_text = 0xFF676767,
    .highlight = 0xFF903909,
    .highlight_text = 0xFFFFF5E3,
    .link_text = 0xFF1C5E75,
    .visited_text = 0xFF1C5E75,
    .window = 0xFFFFFAEF,
    .window_text = 0xFF3D3D3D,
};

constexpr ProvidedColors kDuskColors = {
    .active_text = 0xFF70EBDE,
    .button_face = 0xFF2D3236,
    .button_text = 0xFFB6F6F0,
    .field = 0xFF2D3236,
    .field_text = 0xFFFFFFFF,
    .gray_text = 0xFFA6A6A6,
    .highlight = 0xFFA1BFDE,
    .highlight_text = 0xFF212D3B,
    .link_text = 0xFF70EBDE,
    .visited_text = 0xFF70EBDE,
    .window = 0xFF2D3236,
    .window_text = 0xFFFFFFFF,
};

constexpr ProvidedColors kNightSkyColors = {
    .active_text = 0xFF8080FF,
    .button_face = 0xFF000000,
    .button_text = 0xFFFFEE32,
    .field = 0xFF000000,
    .field_text = 0xFFFFFFFF,
    .gray_text = 0xFFA6A6A6,
    .highlight = 0xFFD6B4FD,
    .highlight_text = 0xFF2B2B2B,
    .link_text = 0xFF8080FF,
    .visited_text = 0xFF8080FF,
    .window = 0xFF000000,
    .window_text = 0xFFFFFFFF,
};

constexpr ProvidedColors kHighContrast1Colors = {
    .active_text = 0xFF8080FF,
    .button_face = 0xFF000000,
    .button_text = 0xFFFFFFFF,
    .field = 0xFF000000,
    .field_text = 0xFFFFFF00,
    .gray_text = 0xFF00FF00,
    .highlight = 0xFF008000,
    .highlight_text = 0xFFFFFFFF,
    .link_text = 0xFF8080FF,
    .visited_text = 0xFF8080FF,
    .window = 0xFF000000,
    .window_text = 0xFFFFFF00,
};

constexpr ProvidedColors kHighContrast2Colors = {
    .active_text = 0xFF8080FF,
    .button_face = 0xFF000000,
    .button_text = 0xFFFFFFFF,
    .field = 0xFF000000,
    .field_text = 0xFF00FF00,
    .gray_text = 0xFFC0C0C0,
    .highlight = 0xFF0000FF,
    .highlight_text = 0xFFFFFFFF,
    .link_text = 0xFF8080FF,
    .visited_text = 0xFF8080FF,
    .window = 0xFF000000,
    .window_text = 0xFF00FF00,
};

constexpr ProvidedColors kHighContrastBlackColors = {
    .active_text = 0xFFFFFF00,
    .button_face = 0xFF000000,
    .button_text = 0xFFFFFFFF,
    .field = 0xFF000000,
    .field_text = 0xFFFFFFFF,
    .gray_text = 0xFF3FF23F,
    .highlight = 0xFF1AEBFF,
    .highlight_text = 0xFF000000,
    .link_text = 0xFFFFFF00,
    .visited_text = 0xFFFFFF00,
    .window = 0xFF000000,
    .window_text = 0xFFFFFFFF,
};

constexpr ProvidedColors kHighContrastWhiteColors = {
    .active_text = 0xFF00009F,
    .button_face = 0xFFFFFFFF,
    .button_text = 0xFF000000,
    .field = 0xFFFFFFFF,
    .field_text = 0xFF000000,
    .gray_text = 0xFF600000,
    .highlight = 0xFF37006E,
    .highlight_text = 0xFFFFFFFF,
    .link_text = 0xFF00009F,
    .visited_text = 0xFF00009F,
    .window = 0xFFFFFFFF,
    .window_text = 0xFF000000,
};

const ProvidedColors& ProvidedColorsOf(bool is_dark, SystemTheme system_theme) {
  switch (system_theme) {
    case SystemTheme::kWindows11:
      return is_dark ? kDarkColors : kWindows11Colors;
    case SystemTheme::kWindows10:
      return is_dark ? kDarkColors : kWindows10Colors;
    case SystemTheme::kAquatic:
      return kAquaticColors;
    case SystemTheme::kDesert:
      return kDesertColors;
    case SystemTheme::kDusk:
      return kDuskColors;
    case SystemTheme::kNightSky:
      return kNightSkyColors;
    case SystemTheme::kHighContrast1:
      return kHighContrast1Colors;
    case SystemTheme::kHighContrast2:
      return kHighContrast2Colors;
    case SystemTheme::kHighContrastBlack:
      return kHighContrastBlackColors;
    case SystemTheme::kHighContrastWhite:
      return kHighContrastWhiteColors;
  }
}

constexpr RGBA32 kActiveSelection = 0xFF1967D2;
constexpr RGBA32 kActiveSelectionText = 0xFFFFFFFF;
constexpr RGBA32 kInactiveSelection = 0xFFC8C8C8;
constexpr RGBA32 kInactiveSelectionText = 0xFF323232;
constexpr RGBA32 kActiveListBoxSelectionDark = 0xFF99C8FF;
constexpr RGBA32 kActiveListBoxSelectionTextDark = 0xFF3B3B3B;
constexpr RGBA32 kInactiveListBoxSelectionDark = 0x4D3B3B3B;
constexpr RGBA32 kInactiveListBoxSelectionTextDark = 0xFF323232;

// GetAccentColorOrDefault(): the system's own is for installed web apps alone.
constexpr RGBA32 kAccent = 0xFF0075FF;

// DefaultSystemColor(), of a keyword that the color provider has nothing for.
Color ThemeColor(CssValueId keyword, bool is_dark) {
  switch (keyword) {
    case CssValueId::kAccentcolor:
      return Color::FromRGBA32(kAccent);
    case CssValueId::kAccentcolortext:
      return Color::kWhite;
    case CssValueId::kInactivecaptiontext:
      return Color::FromRGBA32(0xFF808080);
    case CssValueId::kMark:
      return Color::FromRGBA32(0xFFFFFF00);
    case CssValueId::kMarktext:
      return Color::kBlack;
    case CssValueId::kText:
      return is_dark ? Color::kWhite : Color::kBlack;
    case CssValueId::kSelecteditem:
    case CssValueId::kInternalActiveListBoxSelection:
      return Color::FromRGBA32(is_dark ? kActiveListBoxSelectionDark
                                       : kActiveSelection);
    case CssValueId::kSelecteditemtext:
    case CssValueId::kInternalActiveListBoxSelectionText:
      return Color::FromRGBA32(is_dark ? kActiveListBoxSelectionTextDark
                                       : kActiveSelectionText);
    case CssValueId::kInternalInactiveListBoxSelection:
      return Color::FromRGBA32(is_dark ? kInactiveListBoxSelectionDark
                                       : kInactiveSelection);
    case CssValueId::kInternalInactiveListBoxSelectionText:
      return Color::FromRGBA32(is_dark ? kInactiveListBoxSelectionTextDark
                                       : kInactiveSelectionText);
    case CssValueId::kInternalSpellingErrorColor:
      return Color(255, 0, 0);
    case CssValueId::kInternalGrammarErrorColor:
      return Color(192, 192, 192);
    case CssValueId::kInternalSearchColor:
      return Color(255, 255, 0);
    case CssValueId::kInternalCurrentSearchColor:
      return Color(255, 150, 50);
    case CssValueId::kInternalSearchTextColor:
    case CssValueId::kInternalCurrentSearchTextColor:
      return Color::kBlack;
    default:
      NOTREACHED();
  }
}

}  // namespace

std::optional<SystemTheme> ContrastThemeNamed(std::string_view name) {
  static constexpr auto kThemes =
      base::MakeFixedFlatMap<std::string_view, SystemTheme>({
          {"aquatic", SystemTheme::kAquatic},
          {"desert", SystemTheme::kDesert},
          {"dusk", SystemTheme::kDusk},
          {"night-sky", SystemTheme::kNightSky},
          {"high-contrast-1", SystemTheme::kHighContrast1},
          {"high-contrast-2", SystemTheme::kHighContrast2},
          {"high-contrast-black", SystemTheme::kHighContrastBlack},
          {"high-contrast-white", SystemTheme::kHighContrastWhite},
      });
  const auto theme = kThemes.find(name);
  return theme == kThemes.end() ? std::nullopt
                                : std::optional<SystemTheme>(theme->second);
}

bool IsContrastTheme(SystemTheme theme) {
  return theme >= SystemTheme::kAquatic;
}

Color SystemColor(CssValueId keyword, bool is_dark, SystemTheme system_theme) {
  const ProvidedColors& colors = ProvidedColorsOf(is_dark, system_theme);
  // The keywords that are deprecated are those that stand under a comment:
  // https://drafts.csswg.org/css-color-4/#deprecated-system-colors
  switch (keyword) {
    case CssValueId::kActivetext:
      return Color::FromRGBA32(colors.active_text);
    case CssValueId::kButtonface:
    // Deprecated.
    case CssValueId::kButtonhighlight:
    case CssValueId::kButtonshadow:
    case CssValueId::kThreedface:
      return Color::FromRGBA32(colors.button_face);
    case CssValueId::kButtonborder:
    case CssValueId::kButtontext:
    // Deprecated.
    case CssValueId::kActiveborder:
    case CssValueId::kInactiveborder:
    case CssValueId::kThreeddarkshadow:
    case CssValueId::kThreedhighlight:
    case CssValueId::kThreedlightshadow:
    case CssValueId::kThreedshadow:
    case CssValueId::kWindowframe:
      return Color::FromRGBA32(colors.button_text);
    case CssValueId::kField:
      return Color::FromRGBA32(colors.field);
    case CssValueId::kFieldtext:
      return Color::FromRGBA32(colors.field_text);
    case CssValueId::kGraytext:
      return Color::FromRGBA32(colors.gray_text);
    case CssValueId::kHighlight:
      return Color::FromRGBA32(colors.highlight);
    case CssValueId::kHighlighttext:
      return Color::FromRGBA32(colors.highlight_text);
    case CssValueId::kLinktext:
      return Color::FromRGBA32(colors.link_text);
    case CssValueId::kVisitedtext:
      return Color::FromRGBA32(colors.visited_text);
    case CssValueId::kCanvas:
    // Deprecated.
    case CssValueId::kActivecaption:
    case CssValueId::kAppworkspace:
    case CssValueId::kBackground:
    case CssValueId::kInactivecaption:
    case CssValueId::kInfobackground:
    case CssValueId::kMenu:
    case CssValueId::kScrollbar:
    case CssValueId::kWindow:
      return Color::FromRGBA32(colors.window);
    case CssValueId::kCanvastext:
    // Deprecated.
    case CssValueId::kCaptiontext:
    case CssValueId::kInfotext:
    case CssValueId::kMenutext:
    case CssValueId::kWindowtext:
      return Color::FromRGBA32(colors.window_text);
    default:
      return ThemeColor(keyword, is_dark);
  }
}

Color FocusRingColor(bool is_dark) {
  return is_dark ? Color::FromRGB(0xEE, 0xEE, 0xEE)
                 : Color::FromRGB(0x10, 0x10, 0x10);
}

Color TextLinkColors::TextColor(bool is_dark) const {
  return text.value_or(is_dark ? Color::kWhite : Color::kBlack);
}

Color TextLinkColors::LinkColor(bool is_dark) const {
  return link.value_or(is_dark ? Color::FromRGB(158, 158, 255)
                               : Color::FromRGB(0, 0, 238));
}

Color TextLinkColors::ActiveLinkColor(bool is_dark) const {
  return active_link.value_or(is_dark ? Color::FromRGB(255, 158, 158)
                                      : Color::FromRGB(255, 0, 0));
}

}  // namespace mitto
