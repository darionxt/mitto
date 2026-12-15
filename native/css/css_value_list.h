// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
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
// Values in a row with one separator between them, and the base of the kinds
// of list that write more than that. A parser builds one with Append(), and
// then it does not change.
//
// Upstream: third_party/blink/renderer/core/css/css_value_list.h
// Upstream: third_party/blink/renderer/core/css/css_value_list.cc

#ifndef MITTO_CSS_CSS_VALUE_LIST_H_
#define MITTO_CSS_CSS_VALUE_LIST_H_

#include <stddef.h>

#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssValueList : public CssValue {
 public:
  enum class Separator {
    kSpace,
    kComma,
    kSlash,
  };
  using Values = std::vector<scoped_refptr<const CssValue>>;

  static bool Is(const CssValue& value) {
    return value.type() >= Type::kValueList;
  }

  static scoped_refptr<CssValueList> CreateCommaSeparated();
  static scoped_refptr<CssValueList> CreateSpaceSeparated();
  static scoped_refptr<CssValueList> CreateSlashSeparated();

  explicit CssValueList(Separator separator, Values values = {});

  Values::const_iterator begin() const { return values_.begin(); }
  Values::const_iterator end() const { return values_.end(); }
  size_t size() const { return values_.size(); }
  bool empty() const { return values_.empty(); }
  const CssValue& Item(size_t index) const { return *values_[index]; }
  const CssValue& First() const { return *values_.front(); }
  const CssValue& Last() const { return *values_.back(); }
  const Values& values() const { return values_; }
  Separator separator() const { return separator_; }

  bool HasValue(const CssValue& value) const;
  // A list of the same values that can change, as this one's holders share it.
  scoped_refptr<CssValueList> Copy() const;

  void Append(scoped_refptr<const CssValue> value);
  // Removes each value equal to `value`, and returns whether there was one.
  bool RemoveAll(const CssValue& value);

  std::u16string CssText() const override;

 protected:
  CssValueList(Type type, Separator separator, Values values);
  ~CssValueList() override;

  bool EqualsSameType(const CssValue& other) const override;

 private:
  const Separator separator_;
  Values values_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_VALUE_LIST_H_
