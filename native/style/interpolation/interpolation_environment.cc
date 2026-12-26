// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/interpolation/interpolation_environment.h"

#include "mitto/css/css_value.h"
#include "mitto/style/style_cascade.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

InterpolationEnvironment::InterpolationEnvironment(
    const CssPropertyRef& property,
    const ComputedStyle& base_style,
    StyleResolverState& state,
    StyleCascade& cascade,
    CascadeResolver& resolver)
    : property_(property),
      base_style_(base_style),
      state_(state),
      cascade_(cascade),
      resolver_(resolver) {}

InterpolationEnvironment::~InterpolationEnvironment() = default;

const ComputedStyle* InterpolationEnvironment::ParentStyle() const {
  return state_.is_root_element() && !state_.is_for_pseudo_element()
             ? nullptr
             : &state_.parent_style();
}

scoped_refptr<const CssValue> InterpolationEnvironment::Resolve(
    const CssValue& value) const {
  return cascade_.ResolveKeyframeValue(property_, value, resolver_);
}

}  // namespace mitto
