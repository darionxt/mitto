// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Kalman filter, which estimates from a series of observations of one value
// where it is, how fast it changes and how that speed changes.
//
// Upstream: ui/base/prediction/kalman_filter.h
// Upstream: ui/base/prediction/kalman_filter.cc

#ifndef MITTO_DOM_KALMAN_FILTER_H_
#define MITTO_DOM_KALMAN_FILTER_H_

#include <stdint.h>

#include "ui/gfx/geometry/matrix3_f.h"
#include "ui/gfx/geometry/vector3d_f.h"

namespace mitto {

class KalmanFilter {
 public:
  KalmanFilter();
  KalmanFilter(const KalmanFilter&) = delete;
  KalmanFilter& operator=(const KalmanFilter&) = delete;
  ~KalmanFilter();

  // Will return true only if the kalman filter has seen enough data and is
  // considered as stable.
  bool Stable() const;

  // Update the observation of the system.
  void Update(double observation, double dt);

  void Reset();

  // Get the predicted values from the kalman filter.
  double GetPosition() const { return state_estimation_.x(); }
  double GetVelocity() const { return state_estimation_.y(); }
  double GetAcceleration() const { return state_estimation_.z(); }

 private:
  void Predict(double dt);

  // Estimate of the latent state
  // Symbol: X
  gfx::Vector3dF state_estimation_;

  // The covariance of the difference between prior predicted latent
  // state and posterior estimated latent state (the so-called "innovation".
  // Symbol: P
  gfx::Matrix3F error_covariance_matrix_;

  // Tracks number of update iteration happened at this kalman filter. At the
  // 1st iteration, the state estimate will be updated to the measured value.
  // After a few iterations, the KalmanFilter is considered stable.
  uint32_t iteration_count_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_KALMAN_FILTER_H_
