// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/shaping/run_segmenter.h

#ifndef MITTO_FONTS_RUN_SEGMENTER_H_
#define MITTO_FONTS_RUN_SEGMENTER_H_

#include <stdint.h>

#include <string_view>
#include <vector>

#include "mitto/fonts/font_fallback_priority.h"
#include "mitto/fonts/script_run_iterator.h"
#include "mitto/fonts/symbols_iterator.h"
#include "third_party/icu/source/common/unicode/uscript.h"

namespace mitto::fonts {

// Segments text prior to shaping, into runs of one script and one way to show
// emoji. Blink also cuts vertical text by the orientation of its characters.
class RunSegmenter {
 public:
  // Where the run is in the text, in UTF-16 code units.
  struct Range {
    uint32_t start = 0;
    uint32_t end = 0;
    UScriptCode script = USCRIPT_INVALID_CODE;
    FontFallbackPriority font_fallback_priority = FontFallbackPriority::kText;
  };

  // `text` outlives the segmenter, and is not empty.
  explicit RunSegmenter(std::u16string_view text);

  RunSegmenter(const RunSegmenter&) = delete;
  RunSegmenter& operator=(const RunSegmenter&) = delete;

  ~RunSegmenter();

  // All the runs of a text, which may be empty.
  static std::vector<Range> Segment(std::u16string_view text);

  // Gives the next run. False if there are no more.
  bool Consume(Range* next_range);

 private:
  template <typename Iterator, typename Category>
  void ConsumeIteratorPastLastSplit(Iterator& iterator,
                                    uint32_t* iterator_position,
                                    Category* category);

  const uint32_t size_;
  Range candidate_range_;
  ScriptRunIterator script_run_iterator_;
  SymbolsIterator symbols_iterator_;
  uint32_t last_split_ = 0;
  uint32_t script_run_iterator_position_ = 0;
  uint32_t symbols_iterator_position_ = 0;
  bool at_end_ = false;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_RUN_SEGMENTER_H_
