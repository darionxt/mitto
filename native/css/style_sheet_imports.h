// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// (C) 2002-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2005, 2006, 2008, 2009, 2010, 2012 Apple Inc. All rights
// reserved.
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
// The @import rules of a style sheet, as Blink's CSSParserImpl takes them
// from the top level: each before any rule that parses, but for @charset and
// @layer statements before it, so that a rule that does not parse ends no
// import section. M9's CSS parser takes this over.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_impl.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_import.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_supports_parser.cc
// Upstream: third_party/blink/renderer/core/css/parser/container_query_parser.cc
// Upstream: third_party/blink/renderer/core/css/css_syntax_string_parser.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#ifndef MITTO_CSS_STYLE_SHEET_IMPORTS_H_
#define MITTO_CSS_STYLE_SHEET_IMPORTS_H_

#include <string>
#include <string_view>
#include <vector>

#include "mitto/css/css_selector_parser.h"

namespace mitto {

struct StyleSheetImport {
  // The URL as written, before it resolves against the sheet's. Its layer,
  // supports() and media decide nothing of its fetch here: a false
  // supports(), which loads nothing in Chrome, is a Known Gap.
  std::u16string url;
};

// The imports of `text`, in order, with the selectors of style rules parsed
// in `context`, which decides whether a rule counts.
std::vector<StyleSheetImport> FindStyleSheetImports(
    std::u16string_view text,
    const CssSelectorParserContext& context);

}  // namespace mitto

#endif  // MITTO_CSS_STYLE_SHEET_IMPORTS_H_
