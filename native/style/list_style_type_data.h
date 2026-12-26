// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The value of list-style-type: a counter style by its name or by its symbols,
// or a string. No list-style-type is null.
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
#include "mitto/style/style_tree_id.h"

namespace mitto {

class CssSymbolsValue;

class ListStyleTypeData : public base::RefCounted<ListStyleTypeData> {
 public:
  // The name is of `tree`.
  static scoped_refptr<const ListStyleTypeData> CreateCounterStyle(
      std::u16string_view name,
      StyleTreeId tree);
  static scoped_refptr<const ListStyleTypeData> CreateString(
      std::u16string_view value);
  static scoped_refptr<const ListStyleTypeData> CreateSymbols(
      scoped_refptr<const CssSymbolsValue> symbols);

  ListStyleTypeData(const ListStyleTypeData&) = delete;
  ListStyleTypeData& operator=(const ListStyleTypeData&) = delete;

  bool operator==(const ListStyleTypeData& other) const;

  bool IsCounterStyle() const { return type_ == Type::kCounterStyle; }
  bool IsString() const { return type_ == Type::kString; }
  // symbols().
  bool IsSymbols() const { return type_ == Type::kSymbols; }

  const std::u16string& GetCounterStyleName() const {
    CHECK(IsCounterStyle());
    return name_or_string_;
  }
  // Of the name of a counter style, and else null.
  StyleTreeId Tree() const { return tree_; }
  const std::u16string& GetStringValue() const {
    CHECK(IsString());
    return name_or_string_;
  }
  const CssSymbolsValue& GetSymbols() const {
    CHECK(IsSymbols());
    return *symbols_;
  }

 private:
  friend class base::RefCounted<ListStyleTypeData>;

  enum class Type { kCounterStyle, kString, kSymbols };

  ListStyleTypeData(Type type,
                    std::u16string_view name_or_string,
                    StyleTreeId tree);
  explicit ListStyleTypeData(scoped_refptr<const CssSymbolsValue> symbols);
  ~ListStyleTypeData();

  const Type type_;
  const std::u16string name_or_string_;
  const StyleTreeId tree_;
  const scoped_refptr<const CssSymbolsValue> symbols_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_LIST_STYLE_TYPE_DATA_H_
