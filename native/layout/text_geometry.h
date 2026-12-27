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
//
// Where the characters of text are on its lines, as Blink's FragmentItem and
// LayoutText work it out for a hit test and a range's rects: the members of
// theirs that only geometry reads, which are functions here. No text is SVG's
// or combined upright yet.
//
// Upstream: third_party/blink/renderer/core/layout/inline/fragment_item.cc
// Upstream: third_party/blink/renderer/core/layout/layout_text.cc
// Upstream: third_party/blink/renderer/core/layout/layout_text_fragment.cc

#ifndef MITTO_LAYOUT_TEXT_GEOMETRY_H_
#define MITTO_LAYOUT_TEXT_GEOMETRY_H_

#include <stdint.h>

#include <vector>

#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "ui/gfx/geometry/quad_f.h"

namespace mitto {

class FragmentItem;
class LayoutText;
class OffsetMapping;

// FragmentItem::ComputeTextBoundsRectForHitTest(): the rect of a text item
// that a point hits, snapped to pixels unless it is SVG's, where its container
// fragment is at `inline_root_offset`. No hit test here asks for visual
// overflow, which would add the ink overflow of the glyphs.
PhysicalRect ComputeTextBoundsRectForHitTest(
    const FragmentItem& item,
    const PhysicalOffset& inline_root_offset);

// LayoutText::MapDOMOffsetToTextContentOffset(): turns offsets of the node of
// `text` into offsets of the text content that `mapping` maps, past the white
// space that collapses. False if all of it collapses. The offsets of a
// ::first-letter's text and of the text after it count from where that part
// starts in the node.
bool MapDOMOffsetToTextContentOffset(const LayoutText& text,
                                     const OffsetMapping& mapping,
                                     uint32_t* start,
                                     uint32_t* end);
// LayoutText::AbsoluteQuadsForRange(): the quads in the view of the
// characters of `text` from `start` to `end`, offsets as those above, where an
// `end` of the largest uint32_t is the end of the text.
void AbsoluteQuadsForRange(const LayoutText& text,
                           std::vector<gfx::QuadF>& quads,
                           uint32_t start,
                           uint32_t end);

}  // namespace mitto

#endif  // MITTO_LAYOUT_TEXT_GEOMETRY_H_
