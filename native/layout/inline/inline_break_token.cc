// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_break_token.h"

#include <utility>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/style/computed_style.h"

namespace mitto {

RubyBreakTokenData::RubyBreakTokenData(
    uint32_t open_column_index,
    uint32_t base_end_index,
    std::vector<AnnotationBreakTokenData> annotations)
    : open_column_item_index(open_column_index),
      ruby_base_end_item_index(base_end_index),
      annotation_data(std::move(annotations)) {}

RubyBreakTokenData::~RubyBreakTokenData() = default;

// static
const InlineBreakToken* InlineBreakToken::Create(
    InlineNode node,
    const ComputedStyle* style,
    const InlineItemTextIndex& start,
    unsigned flags /* InlineBreakTokenFlags */,
    const BlockBreakToken* sub_break_token,
    const RubyBreakTokenData* ruby_data) {
  return bindings::MakeGarbageCollected<InlineBreakToken>(
      base::PassKey<InlineBreakToken>(), node, style, start, flags,
      sub_break_token, ruby_data);
}

// static
const InlineBreakToken* InlineBreakToken::CreateForParallelBlockFlow(
    InlineNode node,
    const InlineItemTextIndex& start,
    const BlockBreakToken& child_break_token) {
  return Create(node, &node.Style(), start, kIsInParallelBlockFlow,
                &child_break_token);
}

InlineBreakToken::InlineBreakToken(base::PassKey<InlineBreakToken>,
                                   InlineNode node,
                                   const ComputedStyle* style,
                                   const InlineItemTextIndex& start,
                                   unsigned flags /* InlineBreakTokenFlags */,
                                   const BlockBreakToken* sub_break_token,
                                   const RubyBreakTokenData* ruby_data)
    : BreakToken(node),
      style_(style),
      start_(start),
      sub_break_token_(sub_break_token),
      ruby_data_(ruby_data),
      flags_(flags) {}

InlineBreakToken::~InlineBreakToken() = default;

bool InlineBreakToken::IsInParallelFlow() const {
  return IsInParallelBlockFlow();
}

void InlineBreakToken::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(sub_break_token_);
  visitor->Trace(ruby_data_);
  BreakToken::Trace(visitor);
}

}  // namespace mitto
