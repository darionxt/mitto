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
//
// The colors of Windows, which a page names by a keyword, as Chrome has them
// with no contrast theme, and the other colors of Chrome's own style sheets.
//
// Upstream: third_party/blink/renderer/core/dom/text_link_colors.h
// Upstream: third_party/blink/renderer/core/dom/text_link_colors.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme_default.cc
// Upstream: ui/color/color_provider_utils.cc
// Upstream: ui/color/css_system_color_mixer.cc
// Upstream: ui/color/win/css_system_color_mixer_win.cc

#ifndef MITTO_STYLE_SYSTEM_COLORS_H_
#define MITTO_STYLE_SYSTEM_COLORS_H_

#include <optional>
#include <string_view>

#include "mitto/css/color.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

// Where Windows has the colors from that it gives Chrome: its own, or a
// contrast theme, of which 11 and 10 have four each.
enum class SystemTheme {
  kWindows11,
  kWindows10,
  kAquatic,
  kDesert,
  kDusk,
  kNightSky,
  kHighContrast1,
  kHighContrast2,
  kHighContrastBlack,
  kHighContrastWhite,
};

// The contrast theme that a Machine has under `name`, or nullopt for "none".
std::optional<SystemTheme> ContrastThemeNamed(std::string_view name);

// Whether Chrome forces its colors on a page under `theme`, as it does under
// each contrast theme: https://drafts.csswg.org/css-color-adjust-1/#forced
bool IsContrastTheme(SystemTheme theme);

// What a property gets for `keyword`, a system color, a deprecated one or one
// of Chrome's own style sheets. DefaultSystemColor() has what a color that no
// element's style has gets.
Color SystemColor(CssValueId keyword,
                  bool is_dark,
                  SystemTheme system_theme = SystemTheme::kWindows11);

// -webkit-focus-ring-color.
Color FocusRingColor(bool is_dark);

// The colors that the attributes of a document's body element ask for.
struct TextLinkColors {
  std::optional<Color> text;
  std::optional<Color> link;
  std::optional<Color> active_link;

  // The same, or Chrome's where the attribute is not there.
  Color TextColor(bool is_dark) const;
  Color LinkColor(bool is_dark) const;
  Color ActiveLinkColor(bool is_dark) const;
};

}  // namespace mitto

#endif  // MITTO_STYLE_SYSTEM_COLORS_H_
