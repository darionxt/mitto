// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_break_token.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/style/computed_style.h"

namespace mitto {

// static
const InlineBreakToken* InlineBreakToken::Create(
    InlineNode node,
    const ComputedStyle* style,
    const InlineItemTextIndex& start,
    unsigned flags /* InlineBreakTokenFlags */,
    const BlockBreakToken* sub_break_token) {
  return bindings::MakeGarbageCollected<InlineBreakToken>(
      base::PassKey<InlineBreakToken>(), node, style, start, flags,
      sub_break_token);
}

InlineBreakToken::InlineBreakToken(base::PassKey<InlineBreakToken>,
                                   InlineNode node,
                                   const ComputedStyle* style,
                                   const InlineItemTextIndex& start,
                                   unsigned flags /* InlineBreakTokenFlags */,
                                   const BlockBreakToken* sub_break_token)
    : BreakToken(node),
      style_(style),
      start_(start),
      sub_break_token_(sub_break_token),
      flags_(flags) {}

InlineBreakToken::~InlineBreakToken() = default;

bool InlineBreakToken::IsInParallelFlow() const {
  return false;
}

void InlineBreakToken::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(sub_break_token_);
  BreakToken::Trace(visitor);
}

}  // namespace mitto
