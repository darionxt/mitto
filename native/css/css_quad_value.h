// Copyright (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// Four values that go around a box from its top, such as the offsets of
// border-image-slice, or within rect() in clip.
//
// Upstream: third_party/blink/renderer/core/css/css_quad_value.h

#ifndef MITTO_CSS_CSS_QUAD_VALUE_H_
#define MITTO_CSS_CSS_QUAD_VALUE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssQuadValue final : public CssValue {
 public:
  enum class TypeForSerialization {
    kSerializeAsRect,
    // The sides alone, without the last ones that the others imply.
    kSerializeAsQuad,
  };

  static bool Is(const CssValue& value) { return value.type() == Type::kQuad; }

  CssQuadValue(scoped_refptr<const CssValue> top,
               scoped_refptr<const CssValue> right,
               scoped_refptr<const CssValue> bottom,
               scoped_refptr<const CssValue> left,
               TypeForSerialization serialization_type);
  CssQuadValue(scoped_refptr<const CssValue> all_sides,
               TypeForSerialization serialization_type);

  const CssValue& Top() const { return *top_; }
  const CssValue& Right() const { return *right_; }
  const CssValue& Bottom() const { return *bottom_; }
  const CssValue& Left() const { return *left_; }

  std::u16string CssText() const override;

 private:
  ~CssQuadValue() override;

  // Whatever the two are serialized as, as Blink has it.
  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> top_;
  const scoped_refptr<const CssValue> right_;
  const scoped_refptr<const CssValue> bottom_;
  const scoped_refptr<const CssValue> left_;
  const TypeForSerialization serialization_type_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_QUAD_VALUE_H_
