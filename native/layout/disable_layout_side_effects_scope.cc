// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/disable_layout_side_effects_scope.h"

namespace mitto {

unsigned DisableLayoutSideEffectsScope::count_ = 0;

}  // namespace mitto
