// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2012 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2012 Intel Corporation. All rights reserved.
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
// The kinds of characters that CSS Syntax's tokenizer tells apart.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_idioms.h
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_idioms.cc
// Upstream: third_party/blink/renderer/core/css/css_markup.cc

#ifndef MITTO_CSS_CSS_PARSER_IDIOMS_H_
#define MITTO_CSS_CSS_PARSER_IDIOMS_H_

#include <string>
#include <string_view>

namespace mitto {

inline constexpr char32_t kCssReplacementCharacter = 0xFFFD;

constexpr bool IsAsciiDigit(char32_t c) {
  return c >= '0' && c <= '9';
}

constexpr bool IsAsciiHexDigit(char32_t c) {
  return IsAsciiDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

constexpr bool IsAsciiAlpha(char32_t c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

constexpr int HexValue(char32_t c) {
  if (IsAsciiDigit(c)) {
    return c - '0';
  }
  return (c | 0x20) - 'a' + 10;
}

// HTML's space characters, which Blink takes for CSS's whitespace because it
// does not preprocess \r and \f away.
constexpr bool IsHtmlSpace(char32_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r';
}

constexpr bool IsCssNewLine(char32_t c) {
  return c == '\r' || c == '\n' || c == '\f';
}

constexpr bool IsLeadingSurrogate(char32_t c) {
  return c >= 0xD800 && c <= 0xDBFF;
}

constexpr bool IsTrailingSurrogate(char32_t c) {
  return c >= 0xDC00 && c <= 0xDFFF;
}

// https://drafts.csswg.org/css-syntax/#name-start-code-point
constexpr bool IsNameStartCodePoint(char32_t c) {
  return IsAsciiAlpha(c) || c == '_' || c >= 0x80;
}

// https://drafts.csswg.org/css-syntax/#name-code-point
constexpr bool IsNameCodePoint(char32_t c) {
  return IsNameStartCodePoint(c) || IsAsciiDigit(c) || c == '-';
}

// https://drafts.csswg.org/css-syntax/#check-if-two-code-points-are-a-valid-escape
constexpr bool TwoCharsAreValidEscape(char32_t first, char32_t second) {
  return first == '\\' && !IsCssNewLine(second);
}

// https://drafts.csswg.org/css-syntax/#non-printable-code-point
constexpr bool IsNonPrintableCodePoint(char32_t c) {
  return c <= 0x8 || c == 0xB || (c >= 0xE && c <= 0x1F) || c == 0x7F;
}

// "ident" in CSS Syntax, but for escapes.
bool IsCssTokenizerIdentifier(std::u16string_view string);
// One or more of those with a single space between two, as a font family that
// needs no quotes is.
bool IsCssTokenizerIdentSequence(std::u16string_view string);

void AppendCodePoint(char32_t c, std::u16string& output);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_IDIOMS_H_
