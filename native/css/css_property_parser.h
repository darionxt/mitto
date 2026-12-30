// Copyright (C) 2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 - 2010  Torch Mobile (Beijing) Co. Ltd. All rights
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
// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Parses the value of a declaration, for the property that it names.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_property_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/css_property_parser.cc

#ifndef MITTO_CSS_CSS_PROPERTY_PARSER_H_
#define MITTO_CSS_CSS_PROPERTY_PARSER_H_

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"

namespace mitto {

// What holds the declarations, which decides what they may be.
enum class CssDeclarationHolder {
  // A style rule or a style attribute.
  kStyle,
  kScope,
  kKeyframe,
  kPositionTry,
  // These two take no custom property.
  kPage,
  kPageMargin,
  // These take descriptors, and no property. @function also takes custom
  // properties.
  kFontFace,
  kProperty,
  kCounterStyle,
  kFontPaletteValues,
  kViewTransition,
  kFunction,
};

class CssPropertyParser {
 public:
  // Parses the value up to the end of the stream, and adds what it sets to
  // `properties`: a shorthand's longhands, or the property itself. Returns
  // whether it parsed. `unresolved_property` may be an alias.
  static bool ParseValue(CssPropertyId unresolved_property,
                         bool allow_important_annotation,
                         CssTokenStream& stream,
                         const CssParserContext& context,
                         std::vector<CssPropertyValue>& properties,
                         CssDeclarationHolder holder);

  // The value of a property that is no shorthand, if it is all that the stream
  // has. References in it are an error here.
  static scoped_refptr<const CssValue> ParseSingleValue(
      CssPropertyId unresolved_property,
      CssTokenStream& stream,
      const CssParserContext& context);

  // CSSParser::ParseFont(): what `text` sets as a value of the font shorthand,
  // which a script gives to name a font, or nothing for any other text. It
  // takes neither a CSS-wide keyword nor references.
  static std::vector<CssPropertyValue> ParseFont(
      std::u16string_view text,
      const CssParserContext& context);

  // A CSS-wide keyword that is all the stream has but for `!important`, which
  // `important` gets, or null with nothing consumed.
  static scoped_refptr<const CssValue> ConsumeCssWideKeyword(
      CssTokenStream& stream,
      const CssParserContext& context,
      bool allow_important_annotation,
      bool& important);
};

// Whether `value` of `property_id`, a longhand, may have an element skip its
// contents while nobody sees them, or remember its size: `content-visibility`
// other than `visible` and `hidden`, and `contain-intrinsic-size` with `auto`,
// or either with a reference.
bool MayLockDisplay(CssPropertyId property_id, const CssValue& value);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PROPERTY_PARSER_H_
