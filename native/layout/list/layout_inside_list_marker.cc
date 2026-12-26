// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/list/layout_inside_list_marker.h"

namespace mitto {

LayoutInsideListMarker::LayoutInsideListMarker(Node* node)
    : LayoutInline(node) {
  AddType(kInsideListMarker);
}

const char* LayoutInsideListMarker::GetName() const {
  return "LayoutInsideListMarker";
}

}  // namespace mitto
