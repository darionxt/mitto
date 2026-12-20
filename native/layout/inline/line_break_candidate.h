// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The places where lines may break, with where each line would end, which
// `text-wrap: pretty` and `balance` choose among.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_break_candidate.h
// Upstream: third_party/blink/renderer/core/layout/inline/line_break_candidate.cc

#ifndef MITTO_LAYOUT_INLINE_LINE_BREAK_CANDIDATE_H_
#define MITTO_LAYOUT_INLINE_LINE_BREAK_CANDIDATE_H_

#include <stdint.h>

#include <ostream>
#include <vector>

#include "base/dcheck_is_on.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/inline/inline_item_text_index.h"
#include "mitto/layout/inline/line_break_point.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class InlineItem;
class LineBreaker;
class LineInfo;

//
// Represents a break candidate (break opportunity).
//
struct LineBreakCandidate : public LineBreakPoint {
  CPPGC_DISALLOW_NEW();

 public:
  LineBreakCandidate() = default;
  LineBreakCandidate(const InlineItemTextIndex& offset,
                     const InlineItemTextIndex& end,
                     float pos_no_break,
                     float pos_if_break,
                     float penalty = .0f,
                     bool is_hyphenated = false)
      : LineBreakPoint(offset, end, is_hyphenated),
        pos_no_break(pos_no_break),
        pos_if_break(pos_if_break),
        penalty(penalty) {}
  LineBreakCandidate(const InlineItemTextIndex& offset, float position)
      : LineBreakCandidate(offset, offset, position, position) {}

  bool operator==(const LineBreakCandidate& other) const {
    return LineBreakPoint::operator==(other) &&
           pos_no_break == other.pos_no_break &&
           pos_if_break == other.pos_if_break && penalty == other.penalty;
  }

  // The position when the line doesn't break offset the `offset`.
  float pos_no_break = 0;
  // The position if the line breaks here. This is different from `pos_no_break`
  // if there are trailing spaces, kernings, hyphens, etc.
  float pos_if_break = 0;
  // The line break penalty of this candidate.
  float penalty = 0;

  // Blink keeps this many in the vector itself; mitto reserves them.
  static constexpr uint32_t kInlineCapacity = 128;
};

std::ostream& operator<<(std::ostream& ostream,
                         const LineBreakCandidate& candidate);

//
// A vector of `LineBreakCandidate`.
//
using LineBreakCandidates = std::vector<LineBreakCandidate>;

//
// Provides a context for computing `LineBreakCandidate` from multiple
// `LineInfo` and `InlineItemResult`.
//
class LineBreakCandidateContext {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit LineBreakCandidateContext(LineBreakCandidates& candidates)
      : candidates_(candidates) {}
  LineBreakCandidateContext(const LineBreakCandidateContext&) = delete;
  LineBreakCandidateContext& operator=(const LineBreakCandidateContext&) =
      delete;

  float HyphenPenalty() const { return hyphen_penalty_; }
  void SetHyphenPenalty(float penalty) { hyphen_penalty_ = penalty; }

  enum State : uint8_t { kBreak, kMidWord };
  State GetState() const { return state_; }

  float Position() const { return position_no_snap_; }
  LayoutUnit SnappedPosition() const {
    return LayoutUnit::FromFloatCeil(position_no_snap_);
  }

  const LineBreakCandidates& Candidates() const { return candidates_; }

  const InlineItem* LastItem() const { return last_item_; }
  uint32_t LastEndOffset() const { return last_end_offset_; }
  void SetLast(const InlineItem* item, uint32_t offset) {
    last_item_ = item;
    last_end_offset_ = offset;
  }

  // Append a `LineInfo` to this context.
  bool AppendLine(const LineInfo& line_info, LineBreaker& line_breaker);

  // Append a new `LineBreakCandidate`. This modifies the last candidate if
  // `state` is `kMidWord`, instead of adding a new candidate.
  void Append(State new_state,
              InlineItemTextIndex offset,
              InlineItemTextIndex end,
              float pos_no_break,
              float pos_if_break,
              float penalty = .0f,
              bool is_hyphenated = false);
  void Append(State new_state,
              const InlineItemTextIndex& offset,
              float position);
  void AppendTrailingSpaces(State new_state,
                            const InlineItemTextIndex& offset,
                            float pos_no_break);

  // Append the first/last sentinel. `ScoreLineBreaker` requires these two
  // sentinels.
  void EnsureFirstSentinel(const LineInfo& first_line_info);
  void EnsureLastSentinel(const LineInfo& last_line_info);

 private:
  float position_no_snap_ = .0f;
  State state_ = State::kBreak;
  const InlineItem* last_item_ = nullptr;
  uint32_t last_end_offset_ = 0;
  float hyphen_penalty_ = .0f;
  LineBreakCandidates& candidates_;

#if EXPENSIVE_DCHECKS_ARE_ON()
  void CheckConsistency() const;

  InlineItemTextIndex first_offset_;
#endif  // EXPENSIVE_DCHECKS_ARE_ON()
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LINE_BREAK_CANDIDATE_H_
