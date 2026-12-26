// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/active_interpolations.h"

#include "base/check.h"
#include "mitto/css/css_property.h"
#include "mitto/style/interpolation/interpolation.h"

namespace mitto {

ActiveInterpolations::ActiveInterpolations() = default;

ActiveInterpolations::ActiveInterpolations(ActiveInterpolations&&) = default;

ActiveInterpolations& ActiveInterpolations::operator=(ActiveInterpolations&&) =
    default;

ActiveInterpolations::~ActiveInterpolations() = default;

void ActiveInterpolations::Add(const Interpolation& interpolation) {
  const auto [place, is_new] =
      places_.try_emplace(KeyOf(interpolation.property), stacks_.size());
  if (is_new) {
    stacks_.push_back({&interpolation});
    return;
  }
  if (first_transition_ && place->second < *first_transition_) {
    return;
  }
  Stack& stack = stacks_[place->second];
  if (!interpolation.DependsOnUnderlyingValue()) {
    stack.clear();
  }
  stack.push_back(&interpolation);
}

void ActiveInterpolations::BeginTransitions() {
  DCHECK(!first_transition_);
  first_transition_ = stacks_.size();
}

bool ActiveInterpolations::Contains(const CssPropertyName& property) const {
  return places_.contains(KeyOf(property));
}

// static
ActiveInterpolations::Property ActiveInterpolations::KeyOf(
    const CssPropertyName& property) {
  return Property(property.id(), property.custom_property_name());
}

}  // namespace mitto
