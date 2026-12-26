// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the properties of boxes that a length or a keyword alone does
// not hold.
//
// Upstream: third_party/blink/renderer/core/style/style_aspect_ratio.h
// Upstream: third_party/blink/renderer/core/style/style_aspect_ratio.cc
// Upstream: third_party/blink/renderer/core/style/style_intrinsic_length.h
// Upstream: third_party/blink/renderer/core/style/style_overflow_clip_margin.h
// Upstream: third_party/blink/renderer/core/style/superellipse.h

#ifndef MITTO_STYLE_STYLE_BOX_TYPES_H_
#define MITTO_STYLE_STYLE_BOX_TYPES_H_

#include <stdint.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "mitto/geometry/physical_size.h"
#include "mitto/style/length.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

enum class EAspectRatioType : uint8_t { kAuto, kAutoAndRatio, kRatio };

// aspect-ratio.
class StyleAspectRatio {
 public:
  StyleAspectRatio(EAspectRatioType type, const gfx::SizeF& ratio);

  bool operator==(const StyleAspectRatio& other) const = default;

  // What the property comes to in layout, where a ratio with a zero is auto.
  EAspectRatioType GetType() const {
    return layout_ratio_.IsEmpty() ? EAspectRatioType::kAuto : type_;
  }
  bool IsAuto() const { return GetType() == EAspectRatioType::kAuto; }
  // The ratio in layout's units, which keeps errors of floating point out of
  // the sizes that follow from it.
  const PhysicalSize& GetLayoutRatio() const { return layout_ratio_; }

  // What the property says, also where its ratio has a zero and counts as auto.
  EAspectRatioType GetTypeForComputedStyle() const { return type_; }
  const gfx::SizeF& GetRatio() const { return ratio_; }

 private:
  EAspectRatioType type_;
  gfx::SizeF ratio_;
  PhysicalSize layout_ratio_;
};

// contain-intrinsic-width and -height: none, or a length, where auto may stand
// before either.
class StyleIntrinsicLength {
 public:
  // none.
  StyleIntrinsicLength();
  StyleIntrinsicLength(bool has_auto, std::optional<Length> length);
  StyleIntrinsicLength(const StyleIntrinsicLength& other);
  StyleIntrinsicLength(StyleIntrinsicLength&& other);
  StyleIntrinsicLength& operator=(const StyleIntrinsicLength& other);
  StyleIntrinsicLength& operator=(StyleIntrinsicLength&& other);
  ~StyleIntrinsicLength();

  bool operator==(const StyleIntrinsicLength& other) const = default;

  bool IsNoOp() const { return !has_auto_ && !length_; }
  bool HasAuto() const { return has_auto_; }
  // Has no value for none.
  const std::optional<Length>& GetLength() const { return length_; }

 private:
  bool has_auto_ = false;
  std::optional<Length> length_;
};

// overflow-clip-margin.
class StyleOverflowClipMargin {
 public:
  enum class ReferenceBox : uint8_t { kBorderBox, kPaddingBox, kContentBox };

  static StyleOverflowClipMargin CreateContent() {
    return StyleOverflowClipMargin(ReferenceBox::kContentBox, 0);
  }

  StyleOverflowClipMargin(ReferenceBox reference_box, float margin)
      : reference_box_(reference_box), margin_(margin) {}

  bool operator==(const StyleOverflowClipMargin& other) const = default;

  ReferenceBox GetReferenceBox() const { return reference_box_; }
  // In pixels, a multiple of layout's 1/64.
  float GetMargin() const { return margin_; }

 private:
  ReferenceBox reference_box_;
  float margin_;
};

// A corner's shape, by the parameter of superellipse():
// https://drafts.csswg.org/css-borders-4/#corner-shape-value
class Superellipse {
 public:
  static constexpr float kHighCurvatureThreshold = 16;

  static constexpr Superellipse Bevel() { return Superellipse(0); }
  static constexpr Superellipse Notch() {
    return Superellipse(-std::numeric_limits<double>::infinity());
  }
  static constexpr Superellipse Round() { return Superellipse(1); }
  static constexpr Superellipse Scoop() { return Superellipse(-1); }
  static constexpr Superellipse Squircle() { return Superellipse(2); }
  static constexpr Superellipse Square() {
    return Superellipse(std::numeric_limits<double>::infinity());
  }

  explicit constexpr Superellipse(double parameter) : parameter_(parameter) {}

  constexpr bool operator==(const Superellipse& other) const = default;

  constexpr double Parameter() const { return parameter_; }

  // Very high curvatures are counted as straight as there would be no visual
  // effect. "Degenerate" means that the corner should be considered to have a
  // zero-size rather than consider its size and curvature.
  constexpr bool IsDegenerate() const {
    return parameter_ >= kHighCurvatureThreshold;
  }

  // The exponent of the curve: 2 for a round corner, 1 for a bevel.
  double Exponent() const {
    return std::pow(2, std::clamp<double>(parameter_, -kHighCurvatureThreshold,
                                          kHighCurvatureThreshold));
  }

 private:
  double parameter_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_BOX_TYPES_H_
