// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/column_spanner_path.h"

namespace mitto {

ColumnSpannerPath::ColumnSpannerPath(BlockNode block,
                                     const ColumnSpannerPath* child)
    : box_(block.GetLayoutBox()), child_(child) {}

}  // namespace mitto
