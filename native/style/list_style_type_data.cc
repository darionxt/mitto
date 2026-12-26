// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/list_style_type_data.h"

#include <utility>

#include "mitto/css/css_text_values.h"

namespace mitto {

// static
scoped_refptr<const ListStyleTypeData> ListStyleTypeData::CreateCounterStyle(
    std::u16string_view name,
    StyleTreeId tree) {
  return base::WrapRefCounted(
      new ListStyleTypeData(Type::kCounterStyle, name, tree));
}

// static
scoped_refptr<const ListStyleTypeData> ListStyleTypeData::CreateString(
    std::u16string_view value) {
  return base::WrapRefCounted(
      new ListStyleTypeData(Type::kString, value, StyleTreeId()));
}

// static
scoped_refptr<const ListStyleTypeData> ListStyleTypeData::CreateSymbols(
    scoped_refptr<const CssSymbolsValue> symbols) {
  return base::WrapRefCounted(new ListStyleTypeData(std::move(symbols)));
}

ListStyleTypeData::ListStyleTypeData(Type type,
                                     std::u16string_view name_or_string,
                                     StyleTreeId tree)
    : type_(type), name_or_string_(name_or_string), tree_(tree) {}

ListStyleTypeData::ListStyleTypeData(
    scoped_refptr<const CssSymbolsValue> symbols)
    : type_(Type::kSymbols), symbols_(std::move(symbols)) {
  CHECK(symbols_);
}

bool ListStyleTypeData::operator==(const ListStyleTypeData& other) const {
  return type_ == other.type_ && name_or_string_ == other.name_or_string_ &&
         tree_ == other.tree_ &&
         (symbols_ ? *symbols_ == *other.symbols_ : true);
}

ListStyleTypeData::~ListStyleTypeData() = default;

}  // namespace mitto
