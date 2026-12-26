// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a computed style gives for a property where an animation asks for it.
//
// Upstream: third_party/blink/renderer/core/animation/animation_utils.h
// Upstream: third_party/blink/renderer/core/animation/animation_utils.cc

#ifndef MITTO_DOM_ANIMATION_ANIMATION_UTILS_H_
#define MITTO_DOM_ANIMATION_ANIMATION_UTILS_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value.h"

namespace mitto {

class ComputedStyle;
class CssPropertyName;
class LayoutObject;

// The computed value of a property, or null if the style has none. A transform
// on its way between functions that do not match is a matrix, which goes by the
// box of `layout_object`, or by an empty one without it.
scoped_refptr<const CssValue> KeyframeValueFromComputedStyle(
    const CssPropertyName& property,
    const ComputedStyle& style,
    const LayoutObject* layout_object);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ANIMATION_UTILS_H_
