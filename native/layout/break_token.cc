// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/break_token.h"

namespace mitto {

BreakToken::BreakToken(LayoutInputNode node) : type_(node.Type()) {}

void BreakToken::Trace(cppgc::Visitor* visitor) const {}

}  // namespace mitto
