// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of the section of a table.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_section_layout_algorithm.h

#ifndef MITTO_LAYOUT_TABLE_TABLE_SECTION_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_TABLE_TABLE_SECTION_LAYOUT_ALGORITHM_H_

#include "mitto/layout/block_layout_algorithm.h"

namespace mitto {

// Laid out as a block container for now.
using TableSectionLayoutAlgorithm = BlockLayoutAlgorithm;

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_SECTION_LAYOUT_ALGORITHM_H_
