// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where one property is between the values that two keyframes give it, and how
// the interpolations of all animations of it make up its value.
//
// Blink keeps the values that it converted for as long as nothing changed that
// they went by. Here they are converted each time.
//
// Upstream: third_party/blink/renderer/core/animation/interpolation.h
// Upstream: third_party/blink/renderer/core/animation/invalidatable_interpolation.h
// Upstream: third_party/blink/renderer/core/animation/invalidatable_interpolation.cc
// Upstream: third_party/blink/renderer/core/animation/primitive_interpolation.h

#ifndef MITTO_STYLE_INTERPOLATION_INTERPOLATION_H_
#define MITTO_STYLE_INTERPOLATION_INTERPOLATION_H_

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property.h"
#include "mitto/style/interpolation/composite_operation.h"
#include "mitto/style/style_tree_id.h"

namespace mitto {

class ComputedStyle;
class CssValue;
class InterpolationEnvironment;

// What a keyframe gives one property.
struct KeyframeValue {
  KeyframeValue();
  KeyframeValue(scoped_refptr<const CssValue> value,
                CompositeOperation composite,
                StyleTreeId tree = StyleTreeId(),
                scoped_refptr<const ComputedStyle> style = nullptr,
                scoped_refptr<const ComputedStyle> controls_style = nullptr);
  KeyframeValue(const KeyframeValue&);
  KeyframeValue(KeyframeValue&&);
  KeyframeValue& operator=(const KeyframeValue&);
  KeyframeValue& operator=(KeyframeValue&&);
  ~KeyframeValue();

  // Whether the keyframe is one that no script gave, so that it leaves the
  // property as it is without the animation.
  // https://drafts.csswg.org/web-animations-1/#neutral-value-for-composition
  bool IsNeutral() const { return !value; }
  // How much of the value underneath stays.
  double UnderlyingFraction() const {
    return composite == CompositeOperation::kReplace ? 0 : 1;
  }

  // Null for a neutral keyframe.
  scoped_refptr<const CssValue> value;
  // The style that has the value, for a keyframe of a transition. It says more
  // than `value` where a declaration could not give the same.
  scoped_refptr<const ComputedStyle> style;
  // CSSInterpolationEnvironment::AnimationControlsStyle(): the style whose
  // `interpolate-size` such a value goes by, or null for the one being made.
  scoped_refptr<const ComputedStyle> controls_style;
  CompositeOperation composite = CompositeOperation::kAdd;
  // The tree of the sheet that names in the value are of, or null for a value
  // that a script gave.
  StyleTreeId tree;
  // Whether the value gives way to the other one halfway, as it does in a
  // transition between styles that no type takes in, though their computed
  // values could go over into each other: `caret-color: auto` is no color, but
  // computes to one.
  bool jumps_halfway = false;
  // Whether what a registered custom property gets has the mark that it came
  // from attr(), so that no URL is made of it. A declaration has the mark
  // itself, but a value of a transition has no place for it.
  // https://drafts.csswg.org/css-values-5/#attr-security
  bool is_attr_tainted = false;
};

struct Interpolation {
  Interpolation(CssPropertyName property,
                KeyframeValue start,
                KeyframeValue end,
                double fraction);
  Interpolation(const Interpolation&);
  Interpolation(Interpolation&&);
  Interpolation& operator=(const Interpolation&);
  Interpolation& operator=(Interpolation&&);
  ~Interpolation();

  // Whether what is underneath counts, such as the property's value without
  // the animation.
  bool DependsOnUnderlyingValue() const {
    return start.UnderlyingFraction() != 0 || end.UnderlyingFraction() != 0;
  }

  CssPropertyName property;
  KeyframeValue start;
  KeyframeValue end;
  // How far the property is on the way to `end`, by the keyframe's easing.
  double fraction;
};

// How a transition gets from one value to another.
enum class InterpolationWay {
  // One value gives way to the other halfway, as no type takes both in.
  kNone,
  // A type does, but for all else it counts as that: `display` and its like,
  // and transforms between which a matrix has nothing in between.
  kDiscrete,
  kSmooth,
};
InterpolationWay FindInterpolationWay(const KeyframeValue& start,
                                      const KeyframeValue& end,
                                      InterpolationEnvironment& environment);

// Gives the property of `environment` what `stack` comes to, which is not
// empty: its interpolations from the lowest one up, of which only the first may
// not depend on what is underneath.
// https://drafts.csswg.org/web-animations-1/#calculating-the-result-of-an-effect-stack
void ApplyInterpolationStack(base::span<const Interpolation* const> stack,
                             InterpolationEnvironment& environment);

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_INTERPOLATION_H_
