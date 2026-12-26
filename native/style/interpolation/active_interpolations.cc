// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/active_interpolations.h"

#include "mitto/style/interpolation/interpolation.h"

namespace mitto {

ActiveInterpolations::ActiveInterpolations() = default;

ActiveInterpolations::ActiveInterpolations(ActiveInterpolations&&) = default;

ActiveInterpolations& ActiveInterpolations::operator=(ActiveInterpolations&&) =
    default;

ActiveInterpolations::~ActiveInterpolations() = default;

void ActiveInterpolations::Add(const Interpolation& interpolation) {
  const CssPropertyName& property = interpolation.property;
  const auto [place, is_new] = places_.try_emplace(
      Property(property.id(), property.custom_property_name()), stacks_.size());
  if (is_new) {
    stacks_.push_back({&interpolation});
    return;
  }
  Stack& stack = stacks_[place->second];
  if (!interpolation.DependsOnUnderlyingValue()) {
    stack.clear();
  }
  stack.push_back(&interpolation);
}

}  // namespace mitto
