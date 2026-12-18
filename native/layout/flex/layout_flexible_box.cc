// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/flex/layout_flexible_box.h"

namespace mitto {

LayoutFlexibleBox::LayoutFlexibleBox(Node* node) : LayoutBlock(node) {
  AddType(kFlexibleBox);
}

const char* LayoutFlexibleBox::GetName() const {
  return "LayoutFlexibleBox";
}

}  // namespace mitto
