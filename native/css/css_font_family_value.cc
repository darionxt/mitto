// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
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

#include "mitto/css/css_font_family_value.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/strings/string_util.h"
#include "mitto/css/css_parser_idioms.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

namespace {

// An ident of CSS Syntax with no escapes.
bool IsTokenizerIdentifier(std::u16string_view string) {
  if (string.starts_with(u'-')) {
    string.remove_prefix(1);
  }
  return !string.empty() && IsNameStartCodePoint(string.front()) &&
         std::ranges::all_of(string, &IsNameCodePoint);
}

// Whether the name in no quotes would be something else. Blink takes every
// keyword that is one in any property, and the generic families in any case.
bool NeedsQuoting(std::u16string_view name) {
  switch (CssValueIdFromName(name)) {
    case CssValueId::kInherit:
    case CssValueId::kInitial:
    case CssValueId::kUnset:
    case CssValueId::kRevert:
    case CssValueId::kRevertLayer:
    case CssValueId::kRevertRule:
    case CssValueId::kDefault:
    case CssValueId::kCursive:
    case CssValueId::kFantasy:
    case CssValueId::kMonospace:
    case CssValueId::kSansSerif:
    case CssValueId::kSerif:
    case CssValueId::kSystemUi:
    case CssValueId::kMath:
      return true;
    default:
      return !IsTokenizerIdentifier(name);
  }
}

}  // namespace

CssFontFamilyValue::CssFontFamilyValue(std::u16string name)
    : CssValue(Type::kFontFamily), name_(std::move(name)) {}

CssFontFamilyValue::~CssFontFamilyValue() = default;

std::u16string CssFontFamilyValue::CssText() const {
  if (!NeedsQuoting(name_)) {
    return name_;
  }
  std::u16string text;
  SerializeString(name_, text);
  return text;
}

bool CssFontFamilyValue::EqualsSameType(const CssValue& other) const {
  return name_ == To<CssFontFamilyValue>(other).name_;
}

}  // namespace mitto
