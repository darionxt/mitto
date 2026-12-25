// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

// Upstream: third_party/blink/renderer/core/layout/hit_test_phase.h

#ifndef MITTO_LAYOUT_HIT_TEST_PHASE_H_
#define MITTO_LAYOUT_HIT_TEST_PHASE_H_

namespace mitto {

// The paint phases that a hit test goes through, the last painted first.
enum class HitTestPhase {
  kSelfBlockBackground,
  kDescendantBlockBackgrounds,
  kFloat,
  kForeground,
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_HIT_TEST_PHASE_H_
