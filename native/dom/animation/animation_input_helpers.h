// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a page names in the options and keyframes of an animation.
//
// Upstream: third_party/blink/renderer/core/animation/animation_input_helpers.h
// Upstream: third_party/blink/renderer/core/animation/animation_input_helpers.cc

#ifndef MITTO_DOM_ANIMATION_ANIMATION_INPUT_HELPERS_H_
#define MITTO_DOM_ANIMATION_ANIMATION_INPUT_HELPERS_H_

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/timing_function.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Document;

// The property that `attribute` names in a keyframe, itself or by an alias, as
// marginLeft and cssFloat do, kVariable for the name of a custom property, or
// kInvalid:
// https://drafts.csswg.org/web-animations-1/#animation-property-name-to-idl-attribute-name
CssPropertyId KeyframeAttributeToCssProperty(
    std::u16string_view attribute,
    const bindings::RuntimeFeatureSet& features);

// The name of `property` in a keyframe that getKeyframes() gives.
std::u16string CssPropertyToKeyframeAttribute(const CssPropertyName& property);

// The timing function that `easing` is, or null with a TypeError pending.
// Lengths in it go by the window of `document`, which may be null.
scoped_refptr<const TimingFunction> ParseTimingFunction(
    std::u16string_view easing,
    Document* document,
    bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ANIMATION_INPUT_HELPERS_H_
