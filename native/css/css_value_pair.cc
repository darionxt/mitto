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

#include "mitto/css/css_value_pair.h"

#include <utility>

namespace mitto {

CssValuePair::CssValuePair(scoped_refptr<const CssValue> first,
                           scoped_refptr<const CssValue> second,
                           IdenticalValuesPolicy identical_values_policy)
    : CssValue(Type::kValuePair),
      first_(std::move(first)),
      second_(std::move(second)),
      identical_values_policy_(identical_values_policy) {
  DCHECK(first_);
  DCHECK(second_);
}

CssValuePair::~CssValuePair() = default;

std::u16string CssValuePair::CssText() const {
  std::u16string first = first_->CssText();
  const std::u16string second = second_->CssText();
  if (!KeepIdenticalValues() && first == second) {
    return first;
  }
  return first + u" " + second;
}

bool CssValuePair::EqualsSameType(const CssValue& other) const {
  const auto& pair = To<CssValuePair>(other);
  return *first_ == *pair.first_ && *second_ == *pair.second_ &&
         identical_values_policy_ == pair.identical_values_policy_;
}

}  // namespace mitto
