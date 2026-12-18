// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/grid/layout_grid.h"

namespace mitto {

LayoutGrid::LayoutGrid(Node* node) : LayoutBlock(node) {
  AddType(kGrid);
}

const char* LayoutGrid::GetName() const {
  return "LayoutGrid";
}

}  // namespace mitto
