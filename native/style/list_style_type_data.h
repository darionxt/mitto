// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The value of list-style-type: a counter style by its name, or a string. No
// list-style-type is null.
//
// Upstream: third_party/blink/renderer/core/style/list_style_type_data.h
// Upstream: third_party/blink/renderer/core/style/list_style_type_data.cc

#ifndef MITTO_STYLE_LIST_STYLE_TYPE_DATA_H_
#define MITTO_STYLE_LIST_STYLE_TYPE_DATA_H_

#include <string>
#include <string_view>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"

namespace mitto {

class ListStyleTypeData : public base::RefCounted<ListStyleTypeData> {
 public:
  static scoped_refptr<const ListStyleTypeData> CreateCounterStyle(
      std::u16string_view name);
  static scoped_refptr<const ListStyleTypeData> CreateString(
      std::u16string_view value);

  ListStyleTypeData(const ListStyleTypeData&) = delete;
  ListStyleTypeData& operator=(const ListStyleTypeData&) = delete;

  bool operator==(const ListStyleTypeData& other) const {
    return type_ == other.type_ && name_or_string_ == other.name_or_string_;
  }

  bool IsCounterStyle() const { return type_ == Type::kCounterStyle; }
  bool IsString() const { return type_ == Type::kString; }

  const std::u16string& GetCounterStyleName() const {
    CHECK(IsCounterStyle());
    return name_or_string_;
  }
  const std::u16string& GetStringValue() const {
    CHECK(IsString());
    return name_or_string_;
  }

 private:
  friend class base::RefCounted<ListStyleTypeData>;

  enum class Type { kCounterStyle, kString };

  ListStyleTypeData(Type type, std::u16string_view name_or_string);
  ~ListStyleTypeData();

  const Type type_;
  const std::u16string name_or_string_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_LIST_STYLE_TYPE_DATA_H_
