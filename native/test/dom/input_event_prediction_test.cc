// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the mouse is predicted to go, by what Chromium's own tests of its
// Kalman filter expect.
//
// Upstream: ui/base/prediction/kalman_predictor_unittest.cc

#include "mitto/dom/input_event_prediction.h"

#include <stddef.h>

#include <cmath>
#include <vector>

#include "base/time/time.h"
#include "mitto/dom/kalman_filter.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

namespace {

struct DataSet {
  double initial_observation;
  std::vector<double> observation;
  std::vector<double> position;
  std::vector<double> velocity;
  std::vector<double> acceleration;
};

bool IsNear(double a, double b, double epsilon) {
  return std::abs(a - b) <= epsilon;
}

void ValidateSingleKalmanFilter(const DataSet& data) {
  KalmanFilter kalman_filter;
  constexpr double kEpsilon = 0.001;
  constexpr double kDtMillisecond = 8;
  kalman_filter.Update(data.initial_observation, kDtMillisecond);
  for (size_t i = 0; i < data.observation.size(); i++) {
    kalman_filter.Update(data.observation[i], kDtMillisecond);
    EXPECT_TRUE(
        IsNear(data.position[i], kalman_filter.GetPosition(), kEpsilon));
    EXPECT_TRUE(
        IsNear(data.velocity[i], kalman_filter.GetVelocity(), kEpsilon));
    EXPECT_TRUE(IsNear(data.acceleration[i], kalman_filter.GetAcceleration(),
                       kEpsilon));
  }
}

WebMouseEvent MoveTo(float x, float y, double time_ms) {
  WebMouseEvent event;
  event.position_in_widget = gfx::PointF(x, y);
  event.position_in_screen = gfx::PointF(x + 100, y + 100);
  event.time_stamp = base::TimeTicks() + base::Milliseconds(1000 + time_ms);
  return event;
}

}  // namespace

// Test the a single axle kalman filter behavior with preset datas.
TEST(InputEventPrediction, KalmanFilterPredictedValue) {
  ValidateSingleKalmanFilter(
      {.initial_observation = 0,
       .observation = {1, 2, 3, 4, 5, 6},
       .position = {0.999, 2.007, 3.001, 3.999, 5.000, 6.000},
       .velocity = {0.242, 0.130, 0.122, 0.124, 0.125, 0.125},
       .acceleration = {0.029, 0.000, 0.000, 0.000, 0.000, 0.000}});
  ValidateSingleKalmanFilter(
      {.initial_observation = 0,
       .observation = {1, 2, 4, 8, 16, 32},
       .position = {0.999, 2.007, 3.976, 7.970, 15.950, 31.896},
       .velocity = {0.242, 0.130, 0.298, 0.623, 1.240, 2.475},
       .acceleration = {0.029, 0.000, 0.015, 0.034, 0.065, 0.130}});
}

// The fourth move is the first with something predicted, and what ends the line
// of moves starts the count again.
TEST(InputEventPrediction, NeedsFourMoves) {
  InputEventPrediction prediction;
  const auto count = [&prediction](const WebMouseEvent& event) {
    return prediction.HandleEvents(event, {event}).size();
  };
  EXPECT_EQ(count(MoveTo(1, 1, 0)), 0u);
  EXPECT_EQ(count(MoveTo(1, 1, 8)), 0u);
  EXPECT_EQ(count(MoveTo(1, 1, 16)), 0u);
  EXPECT_EQ(count(MoveTo(1, 1, 24)), 3u);
  // More than 20 ms later.
  EXPECT_EQ(count(MoveTo(1, 1, 45)), 0u);
  EXPECT_EQ(count(MoveTo(1, 1, 53)), 0u);
  EXPECT_EQ(count(MoveTo(1, 1, 61)), 0u);
  EXPECT_EQ(count(MoveTo(1, 1, 69)), 3u);

  WebMouseEvent leave = MoveTo(1, 1, 77);
  leave.type = WebMouseEvent::Type::kMouseLeave;
  EXPECT_EQ(prediction.HandleEvents(leave, {}).size(), 0u);
  EXPECT_EQ(count(MoveTo(1, 1, 85)), 0u);
  EXPECT_EQ(count(MoveTo(1, 1, 93)), 0u);
  EXPECT_EQ(count(MoveTo(1, 1, 101)), 0u);
  prediction.Reset();
  EXPECT_EQ(count(MoveTo(1, 1, 109)), 0u);
}

// One event for each interval between the moves, up to 25 ms on, on the line
// that the moves are on, where the moves that one event stands for count each.
TEST(InputEventPrediction, PredictsALine) {
  InputEventPrediction prediction;
  std::vector<WebMouseEvent> predicted;
  for (int i = 0; i < 20; i += 2) {
    const std::vector<WebMouseEvent> moves = {
        MoveTo(8 * i, 30 - 4 * i, 7 * i),
        MoveTo(8 * (i + 1), 30 - 4 * (i + 1), 7 * (i + 1))};
    predicted = prediction.HandleEvents(moves.back(), moves);
  }
  ASSERT_EQ(predicted.size(), 3u);
  const WebMouseEvent last = MoveTo(8 * 19, 30 - 4 * 19, 7 * 19);
  for (int i = 0; i < 3; ++i) {
    const WebMouseEvent& event = predicted[i];
    EXPECT_TRUE(IsNear(event.position_in_widget.x(), 8 * (20 + i), 0.1));
    EXPECT_TRUE(IsNear(event.position_in_widget.y(), 30 - 4 * (20 + i), 0.1));
    EXPECT_TRUE(event.time_stamp ==
                last.time_stamp + base::Milliseconds(7) * (i + 1));
    // The place on the screen stays that of the move.
    EXPECT_TRUE(event.position_in_screen == last.position_in_screen);
  }
}

}  // namespace mitto
