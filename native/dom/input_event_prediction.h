// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the mouse will be next, by its last moves, for getPredictedEvents().
//
// Upstream: third_party/blink/renderer/platform/widget/input/input_event_prediction.h
// Upstream: third_party/blink/renderer/platform/widget/input/input_event_prediction.cc
// Upstream: ui/base/prediction/kalman_predictor.h
// Upstream: ui/base/prediction/kalman_predictor.cc
// Upstream: ui/base/prediction/input_predictor.h

#ifndef MITTO_DOM_INPUT_EVENT_PREDICTION_H_
#define MITTO_DOM_INPUT_EVENT_PREDICTION_H_

#include <vector>

#include "base/time/time.h"
#include "mitto/dom/kalman_filter.h"
#include "mitto/dom/web_mouse_event.h"

namespace mitto {

class InputEventPrediction {
 public:
  InputEventPrediction();
  InputEventPrediction(const InputEventPrediction&) = delete;
  InputEventPrediction& operator=(const InputEventPrediction&) = delete;
  ~InputEventPrediction();

  // HandleEvents(): the predicted events of `event`, which stands for
  // `coalesced_events`, or for itself alone if there are none. An event of
  // another type than a move ends the line that the predictor follows.
  std::vector<WebMouseEvent> HandleEvents(
      const WebMouseEvent& event,
      const std::vector<WebMouseEvent>& coalesced_events);
  // KalmanPredictor's: that line ends here.
  void Reset();

 private:
  void Update(const WebMouseEvent& event);
  // Return the filtered value of time intervals.
  base::TimeDelta TimeInterval() const;

  // Predictor for each axis.
  KalmanFilter x_predictor_;
  KalmanFilter y_predictor_;
  // Filter to smooth time intervals.
  KalmanFilter time_filter_;
  // The time of the most recent input, or null without one.
  base::TimeTicks last_event_timestamp_;
};

}  // namespace mitto

#endif  // MITTO_DOM_INPUT_EVENT_PREDICTION_H_
