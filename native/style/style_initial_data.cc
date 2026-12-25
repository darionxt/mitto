// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/style/style_initial_data.cc

#include "mitto/style/style_initial_data.h"

#include <utility>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/property_registry.h"
#include "mitto/style/registered_value.h"

namespace mitto {

StyleInitialData::StyleInitialData(const PropertyRegistry& registry,
                                   const ColorContext& context,
                                   const CssParserContext& parser_context) {
  for (const auto& [name, registration] : registry.ActiveRegistrations()) {
    if (!registration->Initial()) {
      continue;
    }
    scoped_refptr<const CssValue> value = ComputeRegisteredValue(
        *registration->Initial(), context, &parser_context);
    variables_.SetData(name,
                       RegisteredVariableData(*value,
                                              /*is_animation_tainted=*/false,
                                              /*is_attr_tainted=*/false));
    variables_.SetValue(name, std::move(value));
  }
}

StyleInitialData::~StyleInitialData() = default;

bool StyleInitialData::operator==(const StyleInitialData& other) const {
  return variables_ == other.variables_;
}

}  // namespace mitto
