// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What `text-wrap: pretty` and `balance` keep from one line of a block to the
// next: the lines broken ahead, and where the chosen breaks are.
//
// Upstream: third_party/blink/renderer/core/layout/inline/score_line_break_context.h

#ifndef MITTO_LAYOUT_INLINE_SCORE_LINE_BREAK_CONTEXT_H_
#define MITTO_LAYOUT_INLINE_SCORE_LINE_BREAK_CONTEXT_H_

#include <stdint.h>

#include <vector>

#include "base/check_op.h"
#include "mitto/layout/inline/line_break_point.h"
#include "mitto/layout/inline/line_info_list.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

// The maximum number of lines for the balancing and the optimal line breaking.
constexpr uint32_t kMaxLinesForBalance = 6;
constexpr uint32_t kMaxLinesForOptimal = 4;

// Blink keeps `kMaxLinesForBalance` of them in the vector itself.
using LineBreakPoints = std::vector<LineBreakPoint>;

//
// Represents states and fields for `ScoreLineBreaker` that should be kept
// across lines in an inline formatting context.
//
// Use `ScoreLineBreakContextOf` to instantiate.
//
class ScoreLineBreakContext {
  CPPGC_STACK_ALLOCATED();

 public:
  ScoreLineBreakContext(const ScoreLineBreakContext&) = delete;
  ScoreLineBreakContext& operator=(const ScoreLineBreakContext&) = delete;

  LineInfoList& GetLineInfoList() { return line_info_list_; }

  LineBreakPoints& GetLineBreakPoints() { return line_break_points_; }
  uint32_t LineBreakPointsIndex() { return line_break_points_index_; }
  // Returns the current `LineBreakPoint` if it exists. The current is
  // incremented by `DidCreateLine()`.
  const LineBreakPoint* CurrentLineBreakPoint() const {
    if (line_break_points_.empty()) {
      return nullptr;
    }
    DCHECK_LT(line_break_points_index_, line_break_points_.size());
    return &line_break_points_[line_break_points_index_];
  }

  // True if `ScoreLineBreaker` can handle next line.
  bool IsActive() const { return line_break_points_.empty() && !is_suspended_; }
  // Suspend (make `IsActive()` false) until the end of the paragraph; i.e.,
  // either the end of the block or a forced break.
  void SuspendUntilEndParagraph() { is_suspended_ = true; }

  // Update states after a line was created.
  void DidCreateLine(bool is_end_paragraph) {
    // Resume from the suspended state if all lines are consumed.
    if (is_suspended_ && is_end_paragraph) [[unlikely]] {
      is_suspended_ = false;
    }

    // Advance the `CurrentLineBreakPoint()` to the next line.
    if (!line_break_points_.empty()) {
      DCHECK_LT(line_break_points_index_, line_break_points_.size());
      if (++line_break_points_index_ >= line_break_points_.size()) {
        line_break_points_.clear();
        line_break_points_index_ = 0;
      }
    }
  }

 protected:
  explicit ScoreLineBreakContext(LineInfoList& line_info_list);
  ~ScoreLineBreakContext();

 private:
  LineInfoList& line_info_list_;
  LineBreakPoints line_break_points_;
  uint32_t line_break_points_index_ = 0;
  bool is_suspended_ = false;
};

//
// Instantiate `ScoreLineBreakContext` with the given `max_lines`.
//
template <uint32_t max_lines>
class ScoreLineBreakContextOf : public ScoreLineBreakContext {
 public:
  ScoreLineBreakContextOf() : ScoreLineBreakContext(line_info_list_instance_) {}

 private:
  LineInfoListOf<max_lines> line_info_list_instance_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_SCORE_LINE_BREAK_CONTEXT_H_
