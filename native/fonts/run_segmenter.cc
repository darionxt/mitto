// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/run_segmenter.cc

#include "mitto/fonts/run_segmenter.h"

#include <algorithm>

#include "base/numerics/safe_conversions.h"

namespace mitto::fonts {

RunSegmenter::RunSegmenter(std::u16string_view text)
    : size_(base::checked_cast<uint32_t>(text.size())),
      script_run_iterator_(text),
      symbols_iterator_(text) {}

RunSegmenter::~RunSegmenter() = default;

// static
std::vector<RunSegmenter::Range> RunSegmenter::Segment(
    std::u16string_view text) {
  std::vector<Range> segments;
  if (text.empty()) {
    return segments;
  }
  RunSegmenter segmenter(text);
  Range segment;
  while (segmenter.Consume(&segment)) {
    segments.push_back(segment);
  }
  return segments;
}

template <typename Iterator, typename Category>
void RunSegmenter::ConsumeIteratorPastLastSplit(Iterator& iterator,
                                                uint32_t* iterator_position,
                                                Category* category) {
  if (*iterator_position <= last_split_ && *iterator_position < size_) {
    while (iterator.Consume(iterator_position, category)) {
      if (*iterator_position > last_split_) {
        return;
      }
    }
  }
}

bool RunSegmenter::Consume(Range* next_range) {
  if (at_end_) {
    return false;
  }

  ConsumeIteratorPastLastSplit(script_run_iterator_,
                               &script_run_iterator_position_,
                               &candidate_range_.script);
  ConsumeIteratorPastLastSplit(symbols_iterator_, &symbols_iterator_position_,
                               &candidate_range_.font_fallback_priority);
  last_split_ =
      std::min(script_run_iterator_position_, symbols_iterator_position_);

  candidate_range_.start = candidate_range_.end;
  candidate_range_.end = last_split_;
  *next_range = candidate_range_;

  at_end_ = last_split_ == size_;
  return true;
}

}  // namespace mitto::fonts
