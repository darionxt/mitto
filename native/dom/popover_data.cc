// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/popover_data.h"

#include "mitto/dom/close_watcher.h"
#include "mitto/dom/element.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

PopoverData::PopoverData(PopoverValueType type) : type_(type) {}

PopoverData::~PopoverData() = default;

void PopoverData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(invoker_);
  visitor->Trace(implicit_anchor_);
  visitor->Trace(previously_focused_element_);
  visitor->Trace(close_watcher_);
}

}  // namespace mitto
