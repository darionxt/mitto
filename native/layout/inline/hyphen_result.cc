// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/hyphen_result.h"

#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/harfbuzz_shaper.h"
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
  const fonts::HarfBuzzShaper shaper(font.cache(), text_);
  shape_result_ =
      base::MakeRefCounted<const base::RefCountedData<fonts::ShapeResult>>(
          shaper.Shape(font, style.Direction(), 0,
                       static_cast<uint32_t>(text_.size())));
}

}  // namespace mitto
