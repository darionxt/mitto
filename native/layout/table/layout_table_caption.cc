// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/layout_table_caption.h"

namespace mitto {

LayoutTableCaption::LayoutTableCaption(Node* node) : LayoutBlockFlow(node) {
  AddType(kTableCaption);
}

const char* LayoutTableCaption::GetName() const {
  return "LayoutTableCaption";
}

bool LayoutTableCaption::CreatesNewFormattingContext() const {
  return true;
}

}  // namespace mitto
