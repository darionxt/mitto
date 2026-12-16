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
// Two values with a space between them, which a pair of equal ones may write
// as one, such as a corner's two radii.
//
// Upstream: third_party/blink/renderer/core/css/css_value_pair.h

#ifndef MITTO_CSS_CSS_VALUE_PAIR_H_
#define MITTO_CSS_CSS_VALUE_PAIR_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssValuePair final : public CssValue {
 public:
  enum class IdenticalValuesPolicy {
    kDropIdenticalValues,
    kKeepIdenticalValues,
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kValuePair;
  }

  CssValuePair(scoped_refptr<const CssValue> first,
               scoped_refptr<const CssValue> second,
               IdenticalValuesPolicy identical_values_policy);

  const CssValue& First() const { return *first_; }
  const CssValue& Second() const { return *second_; }
  bool KeepIdenticalValues() const {
    return identical_values_policy_ ==
           IdenticalValuesPolicy::kKeepIdenticalValues;
  }

  std::u16string CssText() const override;

 private:
  ~CssValuePair() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> first_;
  const scoped_refptr<const CssValue> second_;
  const IdenticalValuesPolicy identical_values_policy_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_VALUE_PAIR_H_
