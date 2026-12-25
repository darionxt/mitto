// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// `ascent-override`, `descent-override` and `line-gap-override`.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_metrics_override.h

#ifndef MITTO_FONTS_FONT_METRICS_OVERRIDE_H_
#define MITTO_FONTS_FONT_METRICS_OVERRIDE_H_

#include <optional>

namespace mitto::fonts {

// Each as a part of the font's size, 1 for 100%, or nullopt for `normal`.
struct FontMetricsOverride {
  std::optional<float> ascent_override;
  std::optional<float> descent_override;
  std::optional<float> line_gap_override;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_METRICS_OVERRIDE_H_
