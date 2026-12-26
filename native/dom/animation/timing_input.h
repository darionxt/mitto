// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The timing that a page's options give an animation effect.
//
// Left out: a delay in percent, which only means something on a timeline with
// a duration. It is a delay of 0, as Blink has it on any other.
//
// Upstream: third_party/blink/renderer/core/animation/timing_input.h
// Upstream: third_party/blink/renderer/core/animation/timing_input.cc

#ifndef MITTO_DOM_ANIMATION_TIMING_INPUT_H_
#define MITTO_DOM_ANIMATION_TIMING_INPUT_H_

#include <optional>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/animation/timing.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Document;

// The timing that `options` give, where a number is the duration, or nullopt
// with a TypeError pending. `document` is the target's, or null.
std::optional<Timing> TimingFromOptions(
    const bindings::UnrestrictedDoubleOrKeyframeEffectOptions& options,
    Document* document,
    bindings::ExceptionState& exception_state);
std::optional<Timing> TimingFromOptions(
    const bindings::EffectTiming& options,
    Document* document,
    bindings::ExceptionState& exception_state);

// Changes `timing` as `options` say, and returns whether that changed anything:
// https://drafts.csswg.org/web-animations-1/#update-the-timing-properties-of-an-animation-effect
// It may leave a TypeError pending.
bool UpdateTiming(Timing& timing,
                  const bindings::OptionalEffectTiming& options,
                  Document* document,
                  bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_TIMING_INPUT_H_
