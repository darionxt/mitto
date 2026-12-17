// Copyright 2022 The Chromium Authors
// Copyright 2024 The Chromium Authors.
// Copyright 2026 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/style_text_types.h"

#include <cmath>

#include "base/numerics/safe_conversions.h"

namespace mitto {

namespace {

int Floor(float size) {
  return base::saturated_cast<int>(std::floor(size));
}

}  // namespace

// static
StyleInitialLetter StyleInitialLetter::Drop(float size) {
  return StyleInitialLetter(size, Floor(size), SinkType::kDrop);
}

// static
StyleInitialLetter StyleInitialLetter::Raise(float size) {
  return StyleInitialLetter(size, 1, SinkType::kRaise);
}

StyleInitialLetter::StyleInitialLetter(float size)
    : StyleInitialLetter(size, Floor(size), SinkType::kOmitted) {}

StyleInitialLetter::StyleInitialLetter(float size, int sink)
    : StyleInitialLetter(size, sink, SinkType::kInteger) {}

StyleInitialLetter::StyleInitialLetter(float size, int sink, SinkType sink_type)
    : size_(size), sink_(sink), sink_type_(sink_type) {
  DCHECK_GE(size_, 1);
  DCHECK_GE(sink_, 1);
}

StyleHyphenateLimitChars::StyleHyphenateLimitChars(unsigned min_word_chars,
                                                   unsigned min_before_chars,
                                                   unsigned min_after_chars)
    : min_word_chars_(base::saturated_cast<uint8_t>(min_word_chars)),
      min_before_chars_(base::saturated_cast<uint8_t>(min_before_chars)),
      min_after_chars_(base::saturated_cast<uint8_t>(min_after_chars)) {}

}  // namespace mitto
