// Copyright 2017 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the value of a keyframe is worked out by: the property that it is for,
// and the element's style around it.
//
// Upstream: third_party/blink/renderer/core/animation/css_interpolation_environment.h
// Upstream: third_party/blink/renderer/core/animation/css_interpolation_environment.cc

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLATION_ENVIRONMENT_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLATION_ENVIRONMENT_H_

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/style/css_property_ref.h"
#include "mitto/style/style_tree_id.h"

namespace mitto {

class CascadeResolver;
class ComputedStyle;
class CssValue;
class PropertyRegistration;
class StyleCascade;
class StyleResolverState;
struct KeyframeValue;

class InterpolationEnvironment {
  STACK_ALLOCATED();

 public:
  // All of them outlive it. `state` gets the values, and `base_style` is the
  // element's style without any animation.
  InterpolationEnvironment(const CssPropertyRef& property,
                           const ComputedStyle& base_style,
                           StyleResolverState& state,
                           StyleCascade& cascade,
                           CascadeResolver& resolver);
  InterpolationEnvironment(const InterpolationEnvironment&) = delete;
  InterpolationEnvironment& operator=(const InterpolationEnvironment&) = delete;
  ~InterpolationEnvironment();

  const CssPropertyRef& property() const { return property_; }
  // That of the property, or null unless it is a registered custom property.
  const PropertyRegistration* registration() const { return registration_; }
  const ComputedStyle& base_style() const { return base_style_; }
  StyleResolverState& state() const { return state_; }
  // That of the element's parent, or null for the root element.
  const ComputedStyle* ParentStyle() const;

  // What the value of `keyframe`, which is not neutral, comes to in the
  // cascade, without references, the keywords that go back to a declaration and
  // the functions that ask the tree of the sheet: `unset` where that is no
  // value of the property, or null for a custom property in a circle.
  scoped_refptr<const CssValue> Resolve(const KeyframeValue& keyframe) const;
  // Gives the property the value, whose names are of `tree`. `is_attr_tainted`
  // is InterpolationValue's.
  void Apply(const CssValue& value,
             StyleTreeId tree,
             bool is_attr_tainted) const;

 private:
  const CssPropertyRef property_;
  const PropertyRegistration* const registration_;
  const ComputedStyle& base_style_;
  StyleResolverState& state_;
  StyleCascade& cascade_;
  CascadeResolver& resolver_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLATION_ENVIRONMENT_H_
