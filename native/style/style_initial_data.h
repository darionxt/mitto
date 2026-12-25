// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The computed initial values of a document's registered custom properties. All
// styles of the document share it, and read from it a property that nothing
// sets for the element. A document that registers none has no such data.
//
// Upstream: third_party/blink/renderer/core/style/style_initial_data.h
// Upstream: third_party/blink/renderer/core/style/style_initial_data.cc

#ifndef MITTO_STYLE_STYLE_INITIAL_DATA_H_
#define MITTO_STYLE_STYLE_INITIAL_DATA_H_

#include <set>
#include <string>
#include <string_view>

#include "base/memory/ref_counted.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/style/style_variables.h"

namespace mitto {

class CssParserContext;
class PropertyRegistry;
struct ColorContext;

class StyleInitialData final : public base::RefCounted<StyleInitialData> {
 public:
  // `context` is of no element, whose initial values depend on none, and of the
  // light color scheme. URLs are relative to that of `parser_context`, the
  // document's.
  StyleInitialData(const PropertyRegistry& registry,
                   const ColorContext& context,
                   const CssParserContext& parser_context);
  StyleInitialData(const StyleInitialData&) = delete;
  StyleInitialData& operator=(const StyleInitialData&) = delete;

  bool operator==(const StyleInitialData& other) const;

  // Null for a property that is not registered or has no initial value.
  const CssVariableData* GetVariableData(std::u16string_view name) const {
    return variables_.GetData(name).value_or(nullptr);
  }
  const CssValue* GetVariableValue(std::u16string_view name) const {
    return variables_.GetValue(name).value_or(nullptr);
  }
  // Adds the names of those with an initial value.
  void CollectVariableNames(std::set<std::u16string>& names) const {
    variables_.CollectNames(names);
  }

 private:
  friend class base::RefCounted<StyleInitialData>;
  ~StyleInitialData();

  StyleVariables variables_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_INITIAL_DATA_H_
