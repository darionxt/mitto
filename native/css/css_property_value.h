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
// One declaration: a property, its value, and whether it is important.
//
// Upstream: third_party/blink/renderer/core/css/css_property_value.h
// Upstream: third_party/blink/renderer/core/css/css_property_value.cc

#ifndef MITTO_CSS_CSS_PROPERTY_VALUE_H_
#define MITTO_CSS_CSS_PROPERTY_VALUE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssPropertyValue {
 public:
  // `shorthand_id` is the shorthand whose value set this one, or kInvalid, and
  // `implicit` is whether that value left this one out. `value` is not null.
  CssPropertyValue(CssPropertyName name,
                   scoped_refptr<const CssValue> value,
                   bool important = false,
                   CssPropertyId shorthand_id = CssPropertyId::kInvalid,
                   bool implicit = false);
  CssPropertyValue(const CssPropertyValue&);
  CssPropertyValue& operator=(const CssPropertyValue&);
  CssPropertyValue(CssPropertyValue&&);
  CssPropertyValue& operator=(CssPropertyValue&&);
  ~CssPropertyValue();

  // Whether both set the same value with the same importance, whatever they set
  // it on.
  bool operator==(const CssPropertyValue& other) const;

  const CssPropertyName& name() const { return name_; }
  CssPropertyId PropertyId() const { return name_.id(); }
  const CssValue& Value() const { return *value_; }
  const scoped_refptr<const CssValue>& ValueRef() const { return value_; }
  bool IsImportant() const { return important_; }
  void SetImportant() { important_ = true; }
  CssPropertyId ShorthandId() const { return shorthand_id_; }
  bool IsSetFromShorthand() const {
    return shorthand_id_ != CssPropertyId::kInvalid;
  }
  bool IsImplicit() const { return implicit_; }

 private:
  CssPropertyName name_;
  scoped_refptr<const CssValue> value_;
  // Blink keeps the shorthand's place among those that set the longhand.
  CssPropertyId shorthand_id_;
  bool important_;
  bool implicit_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PROPERTY_VALUE_H_
