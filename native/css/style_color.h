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
// The system colors, as Blink's StyleColor knows their keywords and its
// LayoutTheme gives their values in the light color scheme with no color
// provider, as CSSParser::ParseSystemColor() asks for them.
//
// Known Gap: Highlight, HighlightText, SelectedItem and SelectedItemText are
// Blink's built-in defaults on every platform, where Chrome takes the
// selection colors from the platform, the Mac's from the system's selected
// text color, which is the user's. Whether a Machine should carry that color
// is M9's question, where computed style first shows it.
//
// Upstream: third_party/blink/renderer/core/css/style_color.cc
// Upstream: third_party/blink/renderer/core/layout/layout_theme.cc
// Upstream: third_party/blink/public/common/renderer_preferences/renderer_preferences.h

#ifndef MITTO_CSS_STYLE_COLOR_H_
#define MITTO_CSS_STYLE_COLOR_H_

#include <optional>
#include <string_view>

#include "mitto/css/color.h"

namespace mitto {

// The value of the system color that `keyword` names, in any case, one of
// those that StyleColor::IsSystemColorIncludingDeprecated() takes, as
// LayoutTheme::DefaultSystemColor() gives it; nullopt for any other string.
std::optional<Color> DefaultSystemColor(std::u16string_view keyword);

}  // namespace mitto

#endif  // MITTO_CSS_STYLE_COLOR_H_
