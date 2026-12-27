// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/kalman_filter.h"

#include <stdint.h>

#include "base/check_op.h"
#include "ui/gfx/geometry/matrix3_f.h"
#include "ui/gfx/geometry/vector3d_f.h"

namespace mitto {
namespace {

constexpr uint32_t kStableIterNum = 4;

constexpr double kSigmaProcess = 0.01;
// Symbol: R
constexpr double kSigmaMeasurement = 1.0;

// Vector to transform estimate to measurement.
// Symbol: H
gfx::Vector3dF MeasurementVector() {
  return gfx::Vector3dF(1.0, 0.0, 0.0);
}

// Matrix that transforms current state to next state
// Symbol: F
gfx::Matrix3F GetStateTransition(double dt) {
  gfx::Matrix3F state_transition = gfx::Matrix3F::Zeros();
  // State translation matrix is basic physics.
  // new_pos = pre_pos + v * dt + 1/2 * a * dt^2.
  // new_v = v + a * dt.
  // new_a = a .
  state_transition.set(1.0, dt, 0.5 * dt * dt, 0.0, 1.0, dt, 0.0, 0.0, 1.0);
  return state_transition;
}

// Symbol: Q
gfx::Matrix3F GetProcessNoise(double dt) {
  const gfx::Vector3dF process_noise(0.5 * dt * dt, dt, 1.0);
  // We model the system noise as noisy force on the pointer.
  // The following matrix describes the impact of that noise on each state.
  return gfx::Matrix3F::FromOuterProduct(
      process_noise, gfx::ScaleVector3d(process_noise, kSigmaProcess));
}

}  // namespace

KalmanFilter::KalmanFilter()
    : error_covariance_matrix_(gfx::Matrix3F::Identity()) {}

KalmanFilter::~KalmanFilter() = default;

bool KalmanFilter::Stable() const {
  return iteration_count_ >= kStableIterNum;
}

void KalmanFilter::Update(double observation, double dt) {
  if (iteration_count_++ == 0) {
    // We only update the state estimation in the first iteration.
    state_estimation_ = gfx::Vector3dF(observation, 0, 0);
    return;
  }
  Predict(dt);
  const gfx::Vector3dF measurement_vector = MeasurementVector();
  // Y = z - H * X
  const double y =
      observation - gfx::DotProduct(measurement_vector, state_estimation_);
  // S = H * P * H' + R
  const double s = gfx::DotProduct(measurement_vector,
                                   gfx::MatrixProduct(error_covariance_matrix_,
                                                      measurement_vector)) +
                   kSigmaMeasurement;
  // K = P * H' * inv(S)
  const gfx::Vector3dF kalman_gain = gfx::ScaleVector3d(
      gfx::MatrixProduct(error_covariance_matrix_, measurement_vector),
      1.0 / s);
  // X = X + K * Y
  state_estimation_ += gfx::ScaleVector3d(kalman_gain, y);
  // I_HK = eye(P) - K * H
  const gfx::Matrix3F i_kh =
      gfx::Matrix3F::Identity() -
      gfx::Matrix3F::FromOuterProduct(kalman_gain, measurement_vector);

  // P = I_KH * P * I_KH' + K * R * K'
  error_covariance_matrix_ =
      gfx::MatrixProduct(gfx::MatrixProduct(i_kh, error_covariance_matrix_),
                         i_kh.Transpose()) +
      gfx::Matrix3F::FromOuterProduct(
          gfx::ScaleVector3d(kalman_gain, kSigmaMeasurement), kalman_gain);
}

void KalmanFilter::Reset() {
  state_estimation_ = gfx::Vector3dF();
  error_covariance_matrix_ = gfx::Matrix3F::Identity();
  iteration_count_ = 0;
}

void KalmanFilter::Predict(double dt) {
  DCHECK_GT(iteration_count_, 0u);
  const gfx::Matrix3F state_transition = GetStateTransition(dt);
  // X = F * X
  state_estimation_ = gfx::MatrixProduct(state_transition, state_estimation_);
  // P = F * P * F' + Q
  error_covariance_matrix_ =
      gfx::MatrixProduct(
          gfx::MatrixProduct(state_transition, error_covariance_matrix_),
          state_transition.Transpose()) +
      GetProcessNoise(dt);
}

}  // namespace mitto
