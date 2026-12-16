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

#include "mitto/css/css_property_value.h"

#include <utility>

namespace mitto {

CssPropertyValue::CssPropertyValue(CssPropertyName name,
                                   scoped_refptr<const CssValue> value,
                                   bool important,
                                   CssPropertyId shorthand_id,
                                   bool implicit)
    : name_(std::move(name)),
      value_(std::move(value)),
      shorthand_id_(shorthand_id),
      important_(important),
      implicit_(implicit) {
  DCHECK(value_);
  DCHECK(!IsCssPropertyAlias(name_.id()));
}

CssPropertyValue::CssPropertyValue(const CssPropertyValue&) = default;
CssPropertyValue& CssPropertyValue::operator=(const CssPropertyValue&) =
    default;
CssPropertyValue::CssPropertyValue(CssPropertyValue&&) = default;
CssPropertyValue& CssPropertyValue::operator=(CssPropertyValue&&) = default;
CssPropertyValue::~CssPropertyValue() = default;

bool CssPropertyValue::operator==(const CssPropertyValue& other) const {
  return important_ == other.important_ && *value_ == *other.value_;
}

}  // namespace mitto
