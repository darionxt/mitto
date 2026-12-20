// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A list of the lines that a line breaker has broken ahead, which the layout
// of those lines takes again.
//
// Upstream: third_party/blink/renderer/core/layout/inline/line_info_list.h

#ifndef MITTO_LAYOUT_INLINE_LINE_INFO_LIST_H_
#define MITTO_LAYOUT_INLINE_LINE_INFO_LIST_H_

#include <stdint.h>

#include <array>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/line_info.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

//
// A `Vector` or `Deque`-like class for `LineInfo`, with a fixed maximum
// capacity.
//
// Use `LineInfoListOf` to instantiate. Algorithms can use this class to
// handle different capacities.
//
class LineInfoList {
  CPPGC_STACK_ALLOCATED();

 public:
  LineInfoList(const LineInfoList&) = delete;
  LineInfoList& operator=(const LineInfoList&) = delete;

  uint32_t Size() const { return size_; }
  bool IsEmpty() const { return !size_; }
  uint32_t MaxLines() const {
    return static_cast<uint32_t>(line_infos_.size());
  }

  // An out-of-bounds `index` hits a `DCHECK`, and gives the value at
  // `index % MaxLines()`.
  LineInfo& operator[](uint32_t index) {
    DCHECK_LT(index, Size());
    return line_infos_[(start_index_ + index) % MaxLines()];
  }
  const LineInfo& operator[](uint32_t index) const {
    DCHECK_LT(index, Size());
    return line_infos_[(start_index_ + index) % MaxLines()];
  }
  // If empty, these hit a `DCHECK`.
  LineInfo& Front() { return (*this)[0]; }
  const LineInfo& Front() const { return (*this)[0]; }
  LineInfo& Back() { return (*this)[Size() - 1]; }
  const LineInfo& Back() const { return (*this)[Size() - 1]; }

  void Shrink(uint32_t size) {
    DCHECK_LT(size, size_);
    size_ = size;
  }
  void Clear() { size_ = start_index_ = 0; }

  LineInfo& Append() {
    DCHECK_LT(size_, MaxLines());
    ++size_;
    return Back();
  }

  void RemoveFront() {
    DCHECK_GT(size_, 0u);
    --size_;
    start_index_ = (start_index_ + 1) % MaxLines();
  }

  // Get the cached `LineInfo` for the `break_token`, remove it from this
  // list, and set `is_cached_out` to `true`. If it doesn't exist, returns an
  // unused instance. The unused instance may be a new instance or a used
  // instance. Callsites are expected to call `LineInfo::Reset()`.
  LineInfo& Get(const InlineBreakToken* break_token, bool& is_cached_out);

 protected:
  LineInfoList() = default;

  // Blink's list holds the address of its subclass's array from its
  // constructor; here the subclass gives it once its array is made.
  void SetLineInfos(base::span<LineInfo> line_infos) {
    line_infos_ = line_infos;
  }

 private:
  LineInfo& UnusedInstance() {
    DCHECK(IsEmpty());
    return line_infos_[0];
  }

  uint32_t size_ = 0;
  uint32_t start_index_ = 0;
  base::span<LineInfo> line_infos_;
};

inline LineInfo& LineInfoList::Get(const InlineBreakToken* break_token,
                                   bool& is_cached_out) {
  DCHECK(!is_cached_out);
  if (IsEmpty()) {
    return UnusedInstance();
  }

  LineInfo& line_info = Front();
  if (break_token ? line_info.Start() == break_token->Start()
                  : line_info.Start().IsZero()) {
    RemoveFront();
    is_cached_out = true;
    return line_info;
  }

  Clear();
  return UnusedInstance();
}

//
// Instantiate `LineInfoList` with the given `max_lines`.
//
template <uint32_t max_lines>
class LineInfoListOf : public LineInfoList {
 public:
  LineInfoListOf() { SetLineInfos(line_infos_instance_); }

 private:
  std::array<LineInfo, max_lines> line_infos_instance_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LINE_INFO_LIST_H_
