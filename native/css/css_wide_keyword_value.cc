// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006 Apple Computer, Inc.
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
// Copyright 2014 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_wide_keyword_value.h"

#include "base/strings/utf_string_conversions.h"

namespace mitto {

// static
bool CssWideKeywordValue::IsCssWideKeywordId(CssValueId value_id) {
  switch (value_id) {
    case CssValueId::kInherit:
    case CssValueId::kInitial:
    case CssValueId::kUnset:
    case CssValueId::kRevert:
    case CssValueId::kRevertLayer:
    case CssValueId::kRevertRule:
      return true;
    default:
      return false;
  }
}

CssWideKeywordValue::CssWideKeywordValue(CssValueId value_id)
    : CssValue(Type::kCssWideKeyword), value_id_(value_id) {
  DCHECK(IsCssWideKeywordId(value_id));
}

CssWideKeywordValue::~CssWideKeywordValue() = default;

std::u16string CssWideKeywordValue::CssText() const {
  return base::ASCIIToUTF16(CssValueName(value_id_));
}

bool CssWideKeywordValue::EqualsSameType(const CssValue& other) const {
  return value_id_ == To<CssWideKeywordValue>(other).value_id_;
}

}  // namespace mitto
