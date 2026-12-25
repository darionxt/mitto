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

#include <stdint.h>

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/types/pass_key.h"
#include "mitto/layout/break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/inline_item_text_index.h"
#include "mitto/layout/inline/inline_node.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class BlockBreakToken;
class ComputedStyle;

// Break information in a ruby annotation.
struct AnnotationBreakTokenData {
  InlineItemTextIndex start;
  // Points to an open tag InlineItem with display:ruby-text.
  uint32_t start_item_index;
  // Points to the corresponding close tag InlineItem.
  uint32_t end_item_index;
};

// Break information for a ruby column.
struct RubyBreakTokenData final
    : public cppgc::GarbageCollected<RubyBreakTokenData> {
  RubyBreakTokenData(uint32_t open_column_index,
                     uint32_t base_end_index,
                     std::vector<AnnotationBreakTokenData> annotations);
  RubyBreakTokenData(const RubyBreakTokenData&) = delete;
  RubyBreakTokenData& operator=(const RubyBreakTokenData&) = delete;
  ~RubyBreakTokenData();

  void Trace(cppgc::Visitor*) const {}

  const uint32_t open_column_item_index;
  const uint32_t ruby_base_end_item_index;
  const std::vector<AnnotationBreakTokenData> annotation_data;
};

// Represents a break token for an inline node.
class InlineBreakToken final : public BreakToken {
 public:
  enum InlineBreakTokenFlags {
    kDefault = 0,
    kIsForcedBreak = 1 << 0,
    kUseFirstLineStyle = 1 << 1,
    kHasClonedBoxDecorations = 1 << 2,
    kIsPastFirstFormattedLine = 1 << 3,
    kIsLineClampDisplacedLine = 1 << 4,
    kIsInParallelBlockFlow = 1 << 5,
  };

  // Creates a break token for a node which did fragment, and can potentially
  // produce more fragments.
  static const InlineBreakToken* Create(
      InlineNode node,
      const ComputedStyle* style,
      const InlineItemTextIndex& start,
      unsigned flags /* InlineBreakTokenFlags */,
      const BlockBreakToken* sub_break_token = nullptr,
      const RubyBreakTokenData* ruby_data = nullptr);

  // Wrap a block break token inside an inline break token. The block break
  // token may for instance be for a float inside an inline formatting context.
  // Wrapping it inside an inline break token makes it possible to resume and
  // place it correctly inside any inline ancestors.
  static const InlineBreakToken* CreateForParallelBlockFlow(
      InlineNode node,
      const InlineItemTextIndex& start,
      const BlockBreakToken& child_break_token);

  // The style at the end of this break token. The next line should start with
  // this style.
  const ComputedStyle* Style() const { return style_.get(); }

  // The point where the next layout should start, or where the previous layout
  // ended.
  const InlineItemTextIndex& Start() const { return start_; }
  uint32_t StartItemIndex() const { return start_.item_index; }
  uint32_t StartTextOffset() const { return start_.text_offset; }

  static bool IsStartEqual(const InlineBreakToken* lhs,
                           const InlineBreakToken* rhs) {
    if (!lhs) {
      return !rhs;
    }
    return rhs && lhs->Start() == rhs->Start();
  }

  bool UseFirstLineStyle() const { return flags_ & kUseFirstLineStyle; }

  // Were the contents of this line completely displaced by the line-clamp
  // ellipsis?
  bool IsLineClampDisplacedLine() const {
    return flags_ & kIsLineClampDisplacedLine;
  }

  bool IsForcedBreak() const { return flags_ & kIsForcedBreak; }

  // The BreakToken when a block-in-inline or float is block-fragmented.
  const BlockBreakToken* GetBlockBreakToken() const {
    return sub_break_token_.Get();
  }

  // Returns a RubyBreakTokenData if a line break happened inside a ruby column.
  const RubyBreakTokenData* RubyData() const { return ruby_data_.Get(); }

  // True if the current position has open tags that has `box-decoration-break:
  // clone`. They should be cloned to the start of the next line.
  bool HasClonedBoxDecorations() const {
    return flags_ & kHasClonedBoxDecorations;
  }

  // Return true if we're past the first formatted line, meaning that we have at
  // least one line with actual inline content (as opposed to e.g. "lines"
  // consisting only of floats).
  bool IsPastFirstFormattedLine() const {
    return flags_ & kIsPastFirstFormattedLine;
  }

  // True if this is to be resumed in a parallel fragmentation flow.
  // https://www.w3.org/TR/css-break-3/#parallel-flows
  bool IsInParallelBlockFlow() const { return flags_ & kIsInParallelBlockFlow; }

  bool IsInParallelFlow() const override;

  InlineBreakToken(base::PassKey<InlineBreakToken>,
                   InlineNode node,
                   const ComputedStyle* style,
                   const InlineItemTextIndex& start,
                   unsigned flags /* InlineBreakTokenFlags */,
                   const BlockBreakToken* sub_break_token,
                   const RubyBreakTokenData* ruby_data);
  ~InlineBreakToken();

  void Trace(cppgc::Visitor* visitor) const override;

 private:
  const scoped_refptr<const ComputedStyle> style_;
  const InlineItemTextIndex start_;
  const cppgc::Member<const BlockBreakToken> sub_break_token_;
  const cppgc::Member<const RubyBreakTokenData> ruby_data_;
  const unsigned flags_;
};

template <>
struct DowncastTraits<InlineBreakToken> {
  static bool AllowFrom(const BreakToken& token) {
    return token.IsInlineType();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_BREAK_TOKEN_H_
