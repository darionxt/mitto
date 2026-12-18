// Copyright 2019 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The custom properties of a style: for each one its tokens, and the computed
// value too where the property is registered with a syntax.
//
// Where Blink keeps them in a trie by the address of the name, a style here
// adds its own to a layer over those that it got from its parent, so that a
// style with none of its own shares all of its parent's.
//
// Upstream: third_party/blink/renderer/core/style/style_variables.h
// Upstream: third_party/blink/renderer/core/style/style_variables.cc
// Upstream: third_party/blink/renderer/core/style/style_inherited_variables.h
// Upstream: third_party/blink/renderer/core/style/style_non_inherited_variables.h

#ifndef MITTO_STYLE_STYLE_VARIABLES_H_
#define MITTO_STYLE_STYLE_VARIABLES_H_

#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_data.h"

namespace mitto {

class StyleVariables {
 public:
  StyleVariables();
  StyleVariables(const StyleVariables& other);
  StyleVariables(StyleVariables&& other);
  StyleVariables& operator=(const StyleVariables& other);
  StyleVariables& operator=(StyleVariables&& other);
  ~StyleVariables();

  bool operator==(const StyleVariables& other) const;

  // nullopt for a property that nothing set, and null for one that is invalid
  // at computed-value time.
  std::optional<const CssVariableData*> GetData(std::u16string_view name) const;
  std::optional<const CssValue*> GetValue(std::u16string_view name) const;

  void SetData(std::u16string_view name,
               scoped_refptr<const CssVariableData> data);
  void SetValue(std::u16string_view name, scoped_refptr<const CssValue> value);

  bool IsEmpty() const { return !layer_; }

  // Adds the names of the properties that GetData() gives something for, null
  // too.
  void CollectNames(std::set<std::u16string>& names) const;

 private:
  struct Entry;
  class Layer;

  // The entry of `name` in a layer that this style alone has.
  Entry& OwnEntry(std::u16string_view name);

  scoped_refptr<Layer> layer_;
};

// The registered properties that do not inherit have a set of their own. Every
// other custom property inherits.
class StyleInheritedVariables : public StyleVariables {};
class StyleNonInheritedVariables : public StyleVariables {};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_VARIABLES_H_
