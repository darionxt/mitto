// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A grid container.
//
// Upstream: third_party/blink/renderer/core/layout/grid/layout_grid.h
// Upstream: third_party/blink/renderer/core/layout/grid/layout_grid.cc

#ifndef MITTO_LAYOUT_GRID_LAYOUT_GRID_H_
#define MITTO_LAYOUT_GRID_LAYOUT_GRID_H_

#include "mitto/layout/layout_block.h"

namespace mitto {

class LayoutGrid final : public LayoutBlock {
 public:
  explicit LayoutGrid(Node* node);

  const char* GetName() const override;
};

template <>
struct DowncastTraits<LayoutGrid> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutGrid();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_LAYOUT_GRID_H_
