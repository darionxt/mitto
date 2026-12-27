// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/input_event_prediction.h"

#include <algorithm>
#include <vector>

#include "base/time/time.h"
#include "mitto/dom/web_mouse_event.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {
namespace {

constexpr float kAccelerationInfluence = 0.5f;
constexpr float kVelocityInfluence = 1.0f;

// When last point is kMaxTimeDelta away, consider it is incontinuous.
constexpr base::TimeDelta kMaxTimeDelta = base::Milliseconds(20);
// Default time interval between events.
constexpr base::TimeDelta kTimeInterval = base::Milliseconds(8);
// Minimum time interval between events.
constexpr base::TimeDelta kMinTimeInterval = base::Milliseconds(2.5);
// Maximum time delta for prediction.
constexpr base::TimeDelta kMaxPredictionTime = base::Milliseconds(25);

}  // namespace

InputEventPrediction::InputEventPrediction() = default;
InputEventPrediction::~InputEventPrediction() = default;

std::vector<WebMouseEvent> InputEventPrediction::HandleEvents(
    const WebMouseEvent& event,
    const std::vector<WebMouseEvent>& coalesced_events) {
  std::vector<WebMouseEvent> predicted_events;
  if (event.type != WebMouseEvent::Type::kMouseMove) {
    Reset();
    return predicted_events;
  }
  for (const WebMouseEvent& coalesced_event : coalesced_events) {
    Update(coalesced_event);
  }
  if (coalesced_events.empty()) {
    Update(event);
  }
  if (!x_predictor_.Stable() || !y_predictor_.Stable()) {
    return predicted_events;
  }

  // AddPredictedEvents() and GeneratePrediction(). Only the place and the time
  // are predicted: what else a move says is that of the event, its place on the
  // screen too, as SetPositionInWidget() leaves that alone.
  const gfx::Vector2dF velocity(x_predictor_.GetVelocity(),
                                y_predictor_.GetVelocity());
  const gfx::Vector2dF acceleration(x_predictor_.GetAcceleration(),
                                    y_predictor_.GetAcceleration());
  const base::TimeDelta interval = TimeInterval();
  for (base::TimeDelta delta = interval; delta <= kMaxPredictionTime;
       delta += interval) {
    const float pred_dt = delta.InMillisecondsF();
    WebMouseEvent predicted_event = event;
    predicted_event.position_in_widget =
        event.position_in_widget +
        gfx::ScaleVector2d(velocity, kVelocityInfluence * pred_dt) +
        gfx::ScaleVector2d(acceleration,
                           kAccelerationInfluence * pred_dt * pred_dt);
    predicted_event.time_stamp = last_event_timestamp_ + delta;
    predicted_events.push_back(predicted_event);
  }
  return predicted_events;
}

void InputEventPrediction::Reset() {
  x_predictor_.Reset();
  y_predictor_.Reset();
  time_filter_.Reset();
  last_event_timestamp_ = base::TimeTicks();
}

void InputEventPrediction::Update(const WebMouseEvent& event) {
  if (!last_event_timestamp_.is_null()) {
    const base::TimeDelta dt = event.time_stamp - last_event_timestamp_;
    if (dt > kMaxTimeDelta) {
      Reset();
    } else {
      time_filter_.Update(dt.InMillisecondsF(), 0);
    }
  }

  const double dt_ms = time_filter_.GetPosition();
  last_event_timestamp_ = event.time_stamp;
  x_predictor_.Update(event.position_in_widget.x(), dt_ms);
  y_predictor_.Update(event.position_in_widget.y(), dt_ms);
}

base::TimeDelta InputEventPrediction::TimeInterval() const {
  return time_filter_.GetPosition()
             ? std::max(kMinTimeInterval,
                        base::Milliseconds(time_filter_.GetPosition()))
             : kTimeInterval;
}

}  // namespace mitto
