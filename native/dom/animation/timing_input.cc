// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/timing_input.h"

#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/css/css_token.h"
#include "mitto/dom/animation/animation_input_helpers.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/cssom/css_unit_value.h"
#include "mitto/style/timing_function.h"

namespace mitto {

namespace {

constexpr char kInvalidDuration[] = "duration must be non-negative or auto";

Timing::FillMode ToFillMode(std::u16string_view name) {
  if (name == u"none") {
    return Timing::FillMode::kNone;
  }
  if (name == u"forwards") {
    return Timing::FillMode::kForwards;
  }
  if (name == u"backwards") {
    return Timing::FillMode::kBackwards;
  }
  if (name == u"both") {
    return Timing::FillMode::kBoth;
  }
  DCHECK(name == u"auto");
  return Timing::FillMode::kAuto;
}

Timing::PlaybackDirection ToPlaybackDirection(std::u16string_view name) {
  if (name == u"reverse") {
    return Timing::PlaybackDirection::kReverse;
  }
  if (name == u"alternate") {
    return Timing::PlaybackDirection::kAlternate;
  }
  if (name == u"alternate-reverse") {
    return Timing::PlaybackDirection::kAlternateReverse;
  }
  DCHECK(name == u"normal");
  return Timing::PlaybackDirection::kNormal;
}

AnimationTimeDelta ToDelay(const bindings::DoubleOrCSSNumericValue& delay,
                           bindings::ExceptionState& exception_state) {
  if (const double* const milliseconds = std::get_if<double>(&delay)) {
    return AnimationTimeDelta::FromMilliseconds(*milliseconds);
  }
  // An end delay that is wrong too throws nothing more.
  if (!std::get<CSSNumericValue*>(delay)->ToUnit(CssUnit::kPercentage) &&
      !exception_state.HadException()) {
    exception_state.ThrowTypeError(
        "Delay must be a finite double or percentage for animation delay.");
  }
  return AnimationTimeDelta();
}

// Whether `duration` is one that an effect takes, or else a TypeError.
bool CheckDuration(
    const bindings::UnrestrictedDoubleOrCSSNumericValueOrDOMString& duration,
    bindings::ExceptionState& exception_state) {
  if (std::holds_alternative<CSSNumericValue*>(duration)) {
    exception_state.ThrowTypeError(
        "Setting duration using CSSNumericValue is not supported.");
    return false;
  }
  const double* const milliseconds = std::get_if<double>(&duration);
  // NaN fails the comparison too.
  if (milliseconds ? !(*milliseconds >= 0)
                   : std::get<std::u16string>(duration) != u"auto") {
    exception_state.ThrowTypeError(kInvalidDuration);
    return false;
  }
  return true;
}

// Puts `value` in `target`, and says in `changed` if it is another one.
template <typename T>
void Assign(T& target, const T& value, bool& changed) {
  if (target != value) {
    target = value;
    changed = true;
  }
}

}  // namespace

std::optional<Timing> TimingFromOptions(
    const bindings::UnrestrictedDoubleOrKeyframeEffectOptions& options,
    Document* document,
    bindings::ExceptionState& exception_state) {
  if (const auto* const effect_options =
          std::get_if<bindings::KeyframeEffectOptions>(&options)) {
    return TimingFromOptions(*effect_options, document, exception_state);
  }
  bindings::EffectTiming timing;
  timing.duration = std::get<double>(options);
  return TimingFromOptions(timing, document, exception_state);
}

std::optional<Timing> TimingFromOptions(
    const bindings::EffectTiming& options,
    Document* document,
    bindings::ExceptionState& exception_state) {
  bindings::OptionalEffectTiming all;
  all.delay = options.delay;
  all.direction = options.direction;
  all.duration = options.duration;
  all.easing = options.easing;
  all.end_delay = options.end_delay;
  all.fill = options.fill;
  all.iteration_start = options.iteration_start;
  all.iterations = options.iterations;
  Timing timing;
  UpdateTiming(timing, all, document, exception_state);
  if (exception_state.HadException()) {
    return std::nullopt;
  }
  timing.AssertValid();
  return timing;
}

bool UpdateTiming(Timing& timing,
                  const bindings::OptionalEffectTiming& options,
                  Document* document,
                  bindings::ExceptionState& exception_state) {
  // 1. to 4. Nothing changes if one of these is not valid.
  if (options.iteration_start && *options.iteration_start < 0) {
    exception_state.ThrowTypeError("iterationStart must be non-negative");
    return false;
  }
  // NaN fails the comparison too.
  if (options.iterations && !(*options.iterations >= 0)) {
    exception_state.ThrowTypeError("iterationCount must be non-negative");
    return false;
  }
  if (options.duration && !CheckDuration(*options.duration, exception_state)) {
    return false;
  }
  scoped_refptr<const TimingFunction> timing_function;
  if (options.easing) {
    timing_function =
        ParseTimingFunction(*options.easing, document, exception_state);
    if (!timing_function) {
      return false;
    }
  }

  // 5. Each member that is there.
  bool changed = false;
  if (options.delay) {
    timing.overrides.Put(Timing::Member::kStartDelay);
    Assign(timing.start_delay, ToDelay(*options.delay, exception_state),
           changed);
  }
  if (options.end_delay) {
    timing.overrides.Put(Timing::Member::kEndDelay);
    Assign(timing.end_delay, ToDelay(*options.end_delay, exception_state),
           changed);
  }
  if (options.fill) {
    timing.overrides.Put(Timing::Member::kFillMode);
    Assign(timing.fill_mode, ToFillMode(*options.fill), changed);
  }
  if (options.iteration_start) {
    timing.overrides.Put(Timing::Member::kIterationStart);
    Assign(timing.iteration_start, *options.iteration_start, changed);
  }
  if (options.iterations) {
    timing.overrides.Put(Timing::Member::kIterationCount);
    Assign(timing.iteration_count, *options.iterations, changed);
  }
  if (options.duration) {
    timing.overrides.Put(Timing::Member::kDuration);
    std::optional<AnimationTimeDelta> duration;
    if (const double* const milliseconds =
            std::get_if<double>(&*options.duration)) {
      duration = AnimationTimeDelta::FromMilliseconds(*milliseconds);
    }
    Assign(timing.iteration_duration, duration, changed);
  }
  if (options.direction) {
    timing.overrides.Put(Timing::Member::kDirection);
    Assign(timing.direction, ToPlaybackDirection(*options.direction), changed);
  }
  if (timing_function) {
    timing.overrides.Put(Timing::Member::kTimingFunction);
    changed = changed || !(*timing.timing_function == *timing_function);
    timing.timing_function = std::move(timing_function);
  }
  return changed;
}

}  // namespace mitto
