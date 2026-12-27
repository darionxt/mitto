// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/layout/text_geometry.h"

#include <algorithm>
#include <limits>
#include <optional>

#include "base/check_op.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/layout/map_coordinates.h"

namespace mitto {

PhysicalRect ComputeTextBoundsRectForHitTest(
    const FragmentItem& item,
    const PhysicalOffset& inline_root_offset) {
  DCHECK(item.IsText());
  const PhysicalOffset offset =
      inline_root_offset + item.OffsetInContainerFragment();
  const PhysicalRect border_rect(offset, item.Size());
  // We should not ignore fractional parts of border_rect in SVG because this
  // item might have much larger screen size than border_rect.
  // See svg/hittest/text-small-font-size.html.
  if (item.IsSvgText()) {
    return border_rect;
  }
  return PhysicalRect(ToPixelSnappedRect(border_rect));
}

bool MapDOMOffsetToTextContentOffset(const LayoutText& text,
                                     const OffsetMapping& mapping,
                                     uint32_t* start,
                                     uint32_t* end) {
  DCHECK_LE(*start, *end);
  // LayoutText::PositionForCaretOffset() is at an offset of the node, and
  // LayoutTextFragment's at one of the node that its text is a part of.
  // NonCollapsedCaretMaxOffset() is the length of its text.
  const auto* const fragment = DynamicTo<LayoutTextFragment>(text);
  const Node* const node =
      fragment ? fragment->AssociatedTextNode() : text.GetNode();
  if (!node) {
    return false;
  }
  const uint32_t text_start = fragment ? fragment->Start() : 0;
  const uint32_t max_offset = static_cast<uint32_t>(text.OriginalText().size());

  // Adjust |start| to the next non-collapsed offset if |start| is collapsed.
  const uint32_t start_offset = text_start + std::min(*start, max_offset);
  std::optional<uint32_t> non_collapsed_start =
      mapping.StartOfNextNonCollapsedContent(*node, start_offset);

  // If all characters after |start| are collapsed, adjust to the last
  // non-collapsed offset.
  if (!non_collapsed_start) {
    non_collapsed_start =
        mapping.EndOfLastNonCollapsedContent(*node, start_offset);

    // If all characters are collapsed, return false.
    if (!non_collapsed_start) {
      return false;
    }
  }

  *start = mapping.GetTextContentOffset(*node, *non_collapsed_start).value();

  // Adjust |end| to the last non-collapsed offset if |end| is collapsed.
  const std::optional<uint32_t> non_collapsed_end =
      mapping.EndOfLastNonCollapsedContent(
          *node, text_start + std::min(*end, max_offset));

  if (!non_collapsed_end || *non_collapsed_end <= *non_collapsed_start) {
    // If all characters in the range are collapsed, make |end| = |start|.
    *end = *start;
  } else {
    *end = mapping.GetTextContentOffset(*node, *non_collapsed_end).value();
  }

  DCHECK_LE(*start, *end);
  return true;
}

void AbsoluteQuadsForRange(const LayoutText& text,
                           std::vector<gfx::QuadF>& quads,
                           uint32_t start,
                           uint32_t end) {
  // Work around signed/unsigned issues, as Blink clamps the offsets to
  // INT_MAX.
  constexpr uint32_t kMaxOffset = std::numeric_limits<int32_t>::max();
  start = std::min(start, kMaxOffset);
  end = std::min(end, kMaxOffset);

  // LayoutText::GetOffsetMapping().
  const OffsetMapping* const mapping = OffsetMapping::GetFor(&text);
  if (!mapping) {
    return;
  }
  if (!MapDOMOffsetToTextContentOffset(text, *mapping, &start, &end)) {
    return;
  }

  // We don't want to add collapsed (i.e., start == end) quads from text
  // fragments that intersect [start, end] only at the boundary, unless they
  // are the only quads found. For example, when we have
  // - text fragments: ABC  DEF  GHI
  // - text offsets:   012  345  678
  // and input range [3, 6], since fragment "DEF" gives non-collapsed quad,
  // we no longer add quads from "ABC" and "GHI" since they are collapsed.
  bool found_non_collapsed_quad = false;
  std::vector<gfx::QuadF> collapsed_quads_candidates;

  // Find fragments that have text for the specified range.
  DCHECK_LE(start, end);
  InlineCursor cursor;
  bool is_last_end_included = false;
  for (cursor.MoveTo(text); cursor; cursor.MoveToNextForSameLayoutObject()) {
    const FragmentItem& item = *cursor.CurrentItem();
    DCHECK(item.IsText());
    bool is_collapsed = false;
    PhysicalRect rect;
    if (!item.IsLayoutGeneratedText()) {
      const TextOffsetRange& offset = item.TextOffset();
      // A forced line break in a collapsed range has no rect.
      if (start > offset.end || end < offset.start ||
          (item.IsLineBreak() && start == end)) {
        is_last_end_included = false;
        continue;
      }
      is_last_end_included = offset.end <= end;
      const uint32_t clamped_start = std::max(start, offset.start);
      const uint32_t clamped_end = std::min(end, offset.end);
      rect = cursor.CurrentLocalRect(clamped_start, clamped_end);
      is_collapsed = clamped_start >= clamped_end;
    } else if (item.IsEllipsis()) {
      continue;
    } else {
      // Hyphens. Include if the last end was included.
      if (!is_last_end_included) {
        continue;
      }
      rect = item.LocalRect();
    }
    gfx::QuadF quad;
    if (const SvgFragmentData* const svg_data = item.GetSvgFragmentData()) {
      gfx::RectF scaled_rect(rect);
      scaled_rect.Offset(svg_data->rect.OffsetFromOrigin());
      quad = item.BuildSvgTransformForBoundingBox().MapQuad(
          gfx::QuadF(scaled_rect));
      const float scaling_factor = item.SvgScalingFactor();
      quad.Scale(1 / scaling_factor, 1 / scaling_factor);
      quad = LocalToAbsoluteQuad(text, quad);
    } else {
      rect.Move(cursor.CurrentOffsetInFirstContainerFragment());
      quad = LocalRectToAbsoluteQuad(text, rect);
    }
    if (!is_collapsed) {
      quads.push_back(quad);
      found_non_collapsed_quad = true;
    } else {
      collapsed_quads_candidates.push_back(quad);
    }
  }
  if (!found_non_collapsed_quad) {
    quads.insert(quads.end(), collapsed_quads_candidates.begin(),
                 collapsed_quads_candidates.end());
  }
}

}  // namespace mitto
