// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/media_values.h"

namespace mitto {

MediaValues::MediaValues() = default;
MediaValues::MediaValues(const MediaValues&) = default;
MediaValues& MediaValues::operator=(const MediaValues&) = default;
MediaValues::~MediaValues() = default;

// A media query's lengths resolve against the root element's font, so the
// root forms of the units equal the others.
// Upstream: third_party/blink/renderer/core/css/media_values.cc
CssFixedLengthResolver::Sizes MediaValues::LengthSizes() const {
  CssFixedLengthResolver::Sizes sizes;
  sizes.em = em_size;
  sizes.rem = em_size;
  sizes.ex = ex_size;
  sizes.rex = ex_size;
  sizes.ch = ch_size;
  sizes.rch = ch_size;
  sizes.ic = ic_size;
  sizes.ric = ic_size;
  sizes.cap = cap_size;
  sizes.rcap = cap_size;
  sizes.lh = line_height;
  sizes.rlh = line_height;
  sizes.of_font = of_initial_font;
  sizes.viewport_width = viewport_width;
  sizes.viewport_height = viewport_height;
  return sizes;
}

}  // namespace mitto
