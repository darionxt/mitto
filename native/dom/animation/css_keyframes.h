// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The keyframes that an @keyframes rule gives an animation, and what a script
// sees of them.
//
// Upstream: third_party/blink/renderer/core/animation/css/css_animations.cc
// Upstream: third_party/blink/renderer/core/animation/css/css_keyframe_effect_model.h
// Upstream: third_party/blink/renderer/core/animation/css/css_keyframe_effect_model.cc

#ifndef MITTO_DOM_ANIMATION_CSS_KEYFRAMES_H_
#define MITTO_DOM_ANIMATION_CSS_KEYFRAMES_H_

#include <memory>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/animation/effect_model.h"
#include "mitto/dom/animation/keyframe_effect_model.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_tree_id.h"
#include "mitto/style/timing_function.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class ComputedStyle;
class Document;
class Element;
class StyleRuleKeyframes;

// CreateKeyframeEffectModel(): that of an animation in `document` whose
// element's text runs in `writing_direction`. `tree` is that of the sheet with
// the rule, `parent_style` is the style that the element inherits from, and
// `default_easing` and `composite` are what the animation has.
// https://drafts.csswg.org/css-animations-2/#keyframes
std::unique_ptr<KeyframeEffectModel> CreateCssKeyframeEffectModel(
    const StyleRuleKeyframes& rule,
    StyleTreeId tree,
    const Document& document,
    const ComputedStyle& parent_style,
    WritingDirectionMode writing_direction,
    scoped_refptr<const TimingFunction> default_easing,
    CompositeOperation composite);

// GetComputedKeyframes(): the keyframes of such a model as getKeyframes() lists
// them for `target`, or for its pseudo-element that is not kPseudoIdNone: with
// computed values, and with what the element has where the first or the last
// keyframe leaves a property out. Null for an effect without a target, whose
// keyframes stay as they are.
KeyframeVector GetComputedCssKeyframes(const KeyframeEffectModel& model,
                                       Element* target,
                                       PseudoId pseudo_id);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_CSS_KEYFRAMES_H_
