// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the inline content of a block goes on in the next line.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_break_token.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_break_token.cc

#ifndef MITTO_LAYOUT_INLINE_INLINE_BREAK_TOKEN_H_
#define MITTO_LAYOUT_INLINE_INLINE_BREAK_TOKEN_H_

#include "base/types/pass_key.h"
#include "mitto/layout/break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/inline_node.h"

namespace mitto {

class InlineBreakToken final : public BreakToken {
 public:
  static const InlineBreakToken* Create(InlineNode node);

  InlineBreakToken(base::PassKey<InlineBreakToken>, InlineNode node);

  bool IsInParallelFlow() const override;
};

template <>
struct DowncastTraits<InlineBreakToken> {
  static bool AllowFrom(const BreakToken& token) {
    return token.IsInlineType();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_BREAK_TOKEN_H_
