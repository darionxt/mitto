// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/post_style_update_scope.h"

#include "mitto/dom/style_engine.h"

namespace mitto {

PostStyleUpdateScope::PostStyleUpdateScope(StyleEngine& engine)
    : engine_(engine), is_outermost_(engine.BeginAnimationUpdate()) {}

PostStyleUpdateScope::~PostStyleUpdateScope() {
  if (is_outermost_) {
    engine_.EndAnimationUpdate();
  }
}

void PostStyleUpdateScope::Apply() {
  if (is_outermost_) {
    engine_.ApplyAnimationUpdates();
  }
}

}  // namespace mitto
