// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Layout that only measures.
//
// Upstream: third_party/blink/renderer/core/layout/disable_layout_side_effects_scope.h
// Upstream: third_party/blink/renderer/core/layout/disable_layout_side_effects_scope.cc

#ifndef MITTO_LAYOUT_DISABLE_LAYOUT_SIDE_EFFECTS_SCOPE_H_
#define MITTO_LAYOUT_DISABLE_LAYOUT_SIDE_EFFECTS_SCOPE_H_

#include "base/check.h"
#include "base/memory/stack_allocated.h"

namespace mitto {

// Setup a scope where this layout is for computing purposes, and that it should
// just return fragments without updating the |LayoutObject| tree and other
// global objects. This is used e.g., when computing MinMax after layout.
class DisableLayoutSideEffectsScope {
  STACK_ALLOCATED();

 public:
  DisableLayoutSideEffectsScope() { ++count_; }
  DisableLayoutSideEffectsScope(const DisableLayoutSideEffectsScope&) = delete;
  DisableLayoutSideEffectsScope& operator=(
      const DisableLayoutSideEffectsScope&) = delete;
  ~DisableLayoutSideEffectsScope() {
    DCHECK(count_);
    --count_;
  }

  static bool IsDisabled() { return count_; }

 private:
  static unsigned count_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_DISABLE_LAYOUT_SIDE_EFFECTS_SCOPE_H_
