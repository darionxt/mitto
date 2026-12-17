// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/list_style_type_data.h"

namespace mitto {

// static
scoped_refptr<const ListStyleTypeData> ListStyleTypeData::CreateCounterStyle(
    std::u16string_view name) {
  return base::WrapRefCounted(new ListStyleTypeData(Type::kCounterStyle, name));
}

// static
scoped_refptr<const ListStyleTypeData> ListStyleTypeData::CreateString(
    std::u16string_view value) {
  return base::WrapRefCounted(new ListStyleTypeData(Type::kString, value));
}

ListStyleTypeData::ListStyleTypeData(Type type,
                                     std::u16string_view name_or_string)
    : type_(type), name_or_string_(name_or_string) {}

ListStyleTypeData::~ListStyleTypeData() = default;

}  // namespace mitto
