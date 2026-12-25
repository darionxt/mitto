// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_length_resolver.h"

#include <algorithm>

#include "base/check_op.h"
#include "base/notreached.h"

namespace mitto {

CssLengthResolver::CssLengthResolver(float zoom) : zoom_(zoom) {
  DCHECK_GT(zoom, 0);
}

CssLengthResolver::CssLengthResolver(const CssLengthResolver&) = default;
CssLengthResolver& CssLengthResolver::operator=(const CssLengthResolver&) =
    default;
CssLengthResolver::~CssLengthResolver() = default;

std::optional<double> CssLengthResolver::SiblingIndex() const {
  return std::nullopt;
}

std::optional<double> CssLengthResolver::SiblingCount() const {
  return std::nullopt;
}

std::optional<double> CssLengthResolver::RandomBaseValue(
    const CssRandomKey& key) const {
  return std::nullopt;
}

std::optional<double> CssLengthResolver::EvaluateAnchor(
    const CssAnchorQuery& query,
    float percentage) const {
  return std::nullopt;
}

// As Blink's ZoomedComputedPixels().
double CssLengthResolver::ComputedPixels(double value, CssUnit unit) const {
  // Divided by 100 first, as Blink does, whose last digits differ otherwise.
  const auto percent_of = [&](std::optional<Viewport> viewport, Side side) {
    return value * (SideOf(viewport, side) / 100) * zoom_;
  };
  switch (unit) {
    case CssUnit::kEms:
    case CssUnit::kQuirkyEms:
    case CssUnit::kExs:
    case CssUnit::kChs:
    case CssUnit::kIcs:
    case CssUnit::kCaps:
    case CssUnit::kLhs:
    case CssUnit::kRems:
    case CssUnit::kRexs:
    case CssUnit::kRchs:
    case CssUnit::kRics:
    case CssUnit::kRcaps:
    case CssUnit::kRlhs:
      return value * FontRelativeSize(unit);
    case CssUnit::kViewportWidth:
      return percent_of(Viewport::kDefault, Side::kWidth);
    case CssUnit::kViewportHeight:
      return percent_of(Viewport::kDefault, Side::kHeight);
    case CssUnit::kViewportInlineSize:
      return percent_of(Viewport::kDefault, Side::kInline);
    case CssUnit::kViewportBlockSize:
      return percent_of(Viewport::kDefault, Side::kBlock);
    case CssUnit::kViewportMin:
      return percent_of(Viewport::kDefault, Side::kMin);
    case CssUnit::kViewportMax:
      return percent_of(Viewport::kDefault, Side::kMax);
    case CssUnit::kSmallViewportWidth:
      return percent_of(Viewport::kSmall, Side::kWidth);
    case CssUnit::kSmallViewportHeight:
      return percent_of(Viewport::kSmall, Side::kHeight);
    case CssUnit::kSmallViewportInlineSize:
      return percent_of(Viewport::kSmall, Side::kInline);
    case CssUnit::kSmallViewportBlockSize:
      return percent_of(Viewport::kSmall, Side::kBlock);
    case CssUnit::kSmallViewportMin:
      return percent_of(Viewport::kSmall, Side::kMin);
    case CssUnit::kSmallViewportMax:
      return percent_of(Viewport::kSmall, Side::kMax);
    case CssUnit::kLargeViewportWidth:
      return percent_of(Viewport::kLarge, Side::kWidth);
    case CssUnit::kLargeViewportHeight:
      return percent_of(Viewport::kLarge, Side::kHeight);
    case CssUnit::kLargeViewportInlineSize:
      return percent_of(Viewport::kLarge, Side::kInline);
    case CssUnit::kLargeViewportBlockSize:
      return percent_of(Viewport::kLarge, Side::kBlock);
    case CssUnit::kLargeViewportMin:
      return percent_of(Viewport::kLarge, Side::kMin);
    case CssUnit::kLargeViewportMax:
      return percent_of(Viewport::kLarge, Side::kMax);
    case CssUnit::kDynamicViewportWidth:
      return percent_of(Viewport::kDynamic, Side::kWidth);
    case CssUnit::kDynamicViewportHeight:
      return percent_of(Viewport::kDynamic, Side::kHeight);
    case CssUnit::kDynamicViewportInlineSize:
      return percent_of(Viewport::kDynamic, Side::kInline);
    case CssUnit::kDynamicViewportBlockSize:
      return percent_of(Viewport::kDynamic, Side::kBlock);
    case CssUnit::kDynamicViewportMin:
      return percent_of(Viewport::kDynamic, Side::kMin);
    case CssUnit::kDynamicViewportMax:
      return percent_of(Viewport::kDynamic, Side::kMax);
    case CssUnit::kContainerWidth:
      return percent_of(std::nullopt, Side::kWidth);
    case CssUnit::kContainerHeight:
      return percent_of(std::nullopt, Side::kHeight);
    case CssUnit::kContainerInlineSize:
      return percent_of(std::nullopt, Side::kInline);
    case CssUnit::kContainerBlockSize:
      return percent_of(std::nullopt, Side::kBlock);
    case CssUnit::kContainerMin:
      return percent_of(std::nullopt, Side::kMin);
    case CssUnit::kContainerMax:
      return percent_of(std::nullopt, Side::kMax);
    default:
      return value * ConversionToCanonicalUnits(unit) * zoom_;
  }
}

double CssLengthResolver::SideOf(std::optional<Viewport> viewport,
                                 Side side) const {
  const auto width = [&] {
    return viewport ? ViewportWidth(*viewport) : ContainerWidth();
  };
  const auto height = [&] {
    return viewport ? ViewportHeight(*viewport) : ContainerHeight();
  };
  switch (side) {
    case Side::kWidth:
      return width();
    case Side::kHeight:
      return height();
    case Side::kInline:
      return IsHorizontalWritingMode() ? width() : height();
    case Side::kBlock:
      return IsHorizontalWritingMode() ? height() : width();
    case Side::kMin:
      return std::min(width(), height());
    case Side::kMax:
      return std::max(width(), height());
  }
}

CssFixedLengthResolver::Sizes::Sizes() = default;
CssFixedLengthResolver::Sizes::Sizes(const Sizes&) = default;
CssFixedLengthResolver::Sizes& CssFixedLengthResolver::Sizes::operator=(
    const Sizes&) = default;
CssFixedLengthResolver::Sizes::~Sizes() = default;

CssFixedLengthResolver::CssFixedLengthResolver(const Sizes& sizes)
    : CssLengthResolver(/*zoom=*/1), sizes_(sizes) {}

CssFixedLengthResolver::CssFixedLengthResolver(const CssFixedLengthResolver&) =
    default;
CssFixedLengthResolver& CssFixedLengthResolver::operator=(
    const CssFixedLengthResolver&) = default;
CssFixedLengthResolver::~CssFixedLengthResolver() = default;

std::optional<double> CssFixedLengthResolver::SiblingIndex() const {
  return sizes_.sibling_index;
}

std::optional<double> CssFixedLengthResolver::SiblingCount() const {
  return sizes_.sibling_count;
}

double CssFixedLengthResolver::FontRelativeSize(CssUnit unit) const {
  switch (unit) {
    case CssUnit::kEms:
    case CssUnit::kQuirkyEms:
      return sizes_.em;
    case CssUnit::kRems:
      return sizes_.rem;
    default:
      break;
  }
  if (sizes_.of_font) {
    return sizes_.of_font.Run(unit);
  }
  switch (unit) {
    case CssUnit::kExs:
      return sizes_.ex;
    case CssUnit::kChs:
      return sizes_.ch;
    case CssUnit::kIcs:
      return sizes_.ic;
    case CssUnit::kCaps:
      return sizes_.cap;
    case CssUnit::kLhs:
      return sizes_.lh;
    case CssUnit::kRexs:
      return sizes_.rex;
    case CssUnit::kRchs:
      return sizes_.rch;
    case CssUnit::kRics:
      return sizes_.ric;
    case CssUnit::kRcaps:
      return sizes_.rcap;
    case CssUnit::kRlhs:
      return sizes_.rlh;
    default:
      NOTREACHED();
  }
}

double CssFixedLengthResolver::ViewportWidth(Viewport viewport) const {
  return sizes_.viewport_width;
}

double CssFixedLengthResolver::ViewportHeight(Viewport viewport) const {
  return sizes_.viewport_height;
}

double CssFixedLengthResolver::ContainerWidth() const {
  return sizes_.viewport_width;
}

double CssFixedLengthResolver::ContainerHeight() const {
  return sizes_.viewport_height;
}

bool CssFixedLengthResolver::IsHorizontalWritingMode() const {
  return true;
}

}  // namespace mitto
