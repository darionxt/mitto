// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The margins that collapse into one.
//
// Upstream: third_party/blink/renderer/core/layout/geometry/margin_strut.h
// Upstream: third_party/blink/renderer/core/layout/geometry/margin_strut.cc

#ifndef MITTO_LAYOUT_GEOMETRY_MARGIN_STRUT_H_
#define MITTO_LAYOUT_GEOMETRY_MARGIN_STRUT_H_

#include <algorithm>

#include "mitto/geometry/layout_unit.h"

namespace mitto {

// This struct is used for the margin collapsing calculation.
struct MarginStrut {
  LayoutUnit positive_margin;
  LayoutUnit negative_margin;

  // Store quirky margins separately, quirky containers need to ignore
  // quirky end margins.  Quirky margins are always default margins,
  // which are always positive.
  LayoutUnit quirky_positive_margin;

  // If this flag is set, we only Append non-quirky margins to this strut.
  // See comment inside BlockLayoutAlgorithm for when this occurs.
  bool is_quirky_container_start = false;

  // If set, we will discard all adjoining margins.
  bool discard_margins = false;

  // Set by containers with `margin-trim: block-start`. Any margins adjacent to
  // the block-start content edge of such containers are to be truncated.
  bool trim_leading_margins = false;

  // Appends negative or positive value to the current margin strut.
  void Append(const LayoutUnit& value, bool is_quirky);

  // Sum up negative and positive margins of this strut.
  LayoutUnit Sum() const {
    if (discard_margins)
      return LayoutUnit();
    return std::max(quirky_positive_margin, positive_margin) + negative_margin;
  }

  // Sum up non-quirky margins of this strut, used by quirky
  // containers to sum up the last margin.
  LayoutUnit QuirkyContainerSum() const {
    if (discard_margins)
      return LayoutUnit();
    return positive_margin + negative_margin;
  }

  // Whether there have been no margins appended to this margin strut.
  bool IsEmpty() const;

  bool operator==(const MarginStrut& other) const;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GEOMETRY_MARGIN_STRUT_H_
