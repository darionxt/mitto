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
// Copyright 2019 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The author of this software is David M. Gay.
//
// Copyright (c) 1991, 2000, 2001 by Lucent Technologies.
// Copyright (C) 2002, 2005, 2006, 2007, 2008, 2010, 2012 Apple Inc.
// All rights reserved.
//
// Permission to use, copy, modify, and distribute this software for any
// purpose without fee is hereby granted, provided that this entire notice
// is included in all copies of any software which is or includes a copy
// or modification of this software and in all copies of the supporting
// documentation for such software.
//
// THIS SOFTWARE IS BEING PROVIDED "AS IS", WITHOUT ANY EXPRESS OR IMPLIED
// WARRANTY.  IN PARTICULAR, NEITHER THE AUTHOR NOR LUCENT MAKES ANY
// REPRESENTATION OR WARRANTY OF ANY KIND CONCERNING THE MERCHANTABILITY
// OF THIS SOFTWARE OR ITS FITNESS FOR ANY PARTICULAR PURPOSE.
//
// How Blink writes CSS identifiers, strings and numbers back:
// https://drafts.csswg.org/cssom/#serialize-an-identifier
//
// Upstream: third_party/blink/renderer/core/css/css_markup.cc
// Upstream: third_party/blink/renderer/core/css/css_numeric_literal_value.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_token.cc
// Upstream: third_party/blink/renderer/platform/wtf/dtoa.cc

#ifndef MITTO_CSS_CSS_SERIALIZATION_H_
#define MITTO_CSS_CSS_SERIALIZATION_H_

#include <string>
#include <string_view>

#include "mitto/css/css_token.h"

namespace mitto {

// Appends `identifier`, escaped as CSSOM's serialize an identifier says, but
// for what it says of the first two characters if `skip_start_checks`, as a
// hash that is no ID has none of an identifier's start.
void SerializeIdentifier(std::u16string_view identifier,
                         std::u16string& append_to,
                         bool skip_start_checks = false);

// Appends `string` in double quotes, escaped as CSSOM's serialize a string
// says.
void SerializeString(std::u16string_view string, std::u16string& append_to);

// A numeric value as Blink's CSSNumericLiteralValue writes it: an integer as
// the nearest int, and any other value with at most six significant digits
// and its unit, such as "0.833333dppx" or "4.29497e+09".
std::u16string NumericLiteralCssText(double value, CssUnit unit);

// A number as ECMAScript writes it, and one with at most `precision`
// significant digits, six where Blink appends a number to a string.
std::u16string ShortestNumberText(double value);
std::u16string PrecisionNumberText(double value, int precision);
std::u16string SixDigitNumberText(double value);

// Appends `token`, which is not the end of the input, as Blink writes one
// back.
void SerializeToken(const CssToken& token, std::u16string& append_to);
// Whether `first` and `second`, written next to each other, read back as
// something else without a comment between them:
// https://drafts.csswg.org/css-syntax/#serialization
bool NeedsCommentBetween(const CssToken& first, const CssToken& second);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_SERIALIZATION_H_
