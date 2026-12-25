// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/hyphen_result.h"

#include <stdint.h>

#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/run_segmenter.h"
#include "mitto/style/computed_style.h"

namespace mitto {

HyphenResult::HyphenResult() = default;

HyphenResult::HyphenResult(const ComputedStyle& style) {
  Shape(style);
}

HyphenResult::HyphenResult(const HyphenResult&) = default;

HyphenResult& HyphenResult::operator=(const HyphenResult&) = default;

HyphenResult::~HyphenResult() = default;

void HyphenResult::Shape(const ComputedStyle& style) {
  text_ = style.HyphenString();
  const fonts::Font& font = style.GetFont()->GetFont();
  const auto shape = [&](const fonts::HarfBuzzShaper& shaper) {
    return base::MakeRefCounted<const base::RefCountedData<fonts::ShapeResult>>(
        shaper.Shape(font, style.Direction(), 0,
                     static_cast<uint32_t>(text_.size())));
  };
  if (font.description().orientation ==
          fonts::FontOrientation::kVerticalMixed &&
      !text_.empty()) [[unlikely]] {
    // Blink keeps the hyphen in 16-bit storage here, as its HarfBuzzShaper
    // skips run segmentation for 8-bit text, so that the hyphen takes the
    // orientation of its characters. The shaper here skips it for text all of
    // Latin-1, so the hyphen is cut by orientation before it.
    const std::vector<fonts::RunSegmenter::Range> segments =
        fonts::RunSegmenter::Segment(text_,
                                     fonts::FontOrientation::kVerticalMixed);
    shape_result_ = shape(fonts::HarfBuzzShaper(font.cache(), text_, segments));
    return;
  }
  shape_result_ = shape(fonts::HarfBuzzShaper(font.cache(), text_));
}

}  // namespace mitto
