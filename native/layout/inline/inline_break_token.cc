// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_break_token.h"

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

// static
const InlineBreakToken* InlineBreakToken::Create(InlineNode node) {
  return bindings::MakeGarbageCollected<InlineBreakToken>(
      base::PassKey<InlineBreakToken>(), node);
}

InlineBreakToken::InlineBreakToken(base::PassKey<InlineBreakToken>,
                                   InlineNode node)
    : BreakToken(node) {}

bool InlineBreakToken::IsInParallelFlow() const {
  return false;
}

}  // namespace mitto
