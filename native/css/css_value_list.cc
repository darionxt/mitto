// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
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

#include "mitto/css/css_value_list.h"

#include <algorithm>
#include <string_view>
#include <utility>

namespace mitto {

namespace {

std::u16string_view SeparatorText(CssValueList::Separator separator) {
  switch (separator) {
    case CssValueList::Separator::kSpace:
      return u" ";
    case CssValueList::Separator::kComma:
      return u", ";
    case CssValueList::Separator::kSlash:
      return u" / ";
  }
}

}  // namespace

// static
scoped_refptr<CssValueList> CssValueList::CreateCommaSeparated() {
  return base::MakeRefCounted<CssValueList>(Separator::kComma);
}

// static
scoped_refptr<CssValueList> CssValueList::CreateSpaceSeparated() {
  return base::MakeRefCounted<CssValueList>(Separator::kSpace);
}

// static
scoped_refptr<CssValueList> CssValueList::CreateSlashSeparated() {
  return base::MakeRefCounted<CssValueList>(Separator::kSlash);
}

CssValueList::CssValueList(Separator separator, Values values)
    : CssValueList(Type::kValueList, separator, std::move(values)) {}

CssValueList::CssValueList(Type type, Separator separator, Values values)
    : CssValue(type), separator_(separator), values_(std::move(values)) {
  DCHECK(Is(*this));
}

CssValueList::~CssValueList() = default;

bool CssValueList::HasValue(const CssValue& value) const {
  return std::ranges::any_of(
      values_, [&](const auto& item) { return item && *item == value; });
}

scoped_refptr<CssValueList> CssValueList::Copy() const {
  DCHECK_EQ(type(), Type::kValueList);
  return base::MakeRefCounted<CssValueList>(separator_, values_);
}

void CssValueList::Append(scoped_refptr<const CssValue> value) {
  values_.push_back(std::move(value));
}

bool CssValueList::RemoveAll(const CssValue& value) {
  return std::erase_if(values_, [&](const auto& item) {
           return item && *item == value;
         }) > 0;
}

std::u16string CssValueList::CssText() const {
  std::u16string text;
  for (const scoped_refptr<const CssValue>& value : values_) {
    // An item that writes nothing at the start gets no separator after it, as
    // in Blink.
    if (!text.empty()) {
      text += SeparatorText(separator_);
    }
    text += value ? value->CssText() : u" ";
  }
  return text;
}

bool CssValueList::EqualsSameType(const CssValue& other) const {
  const auto& list = To<CssValueList>(other);
  return separator_ == list.separator_ &&
         CssValuesEquivalent(values_, list.values_);
}

}  // namespace mitto
