// (C) 1999 Lars Knoll (knoll@kde.org)
// (C) 2000 Gunnstein Lye (gunnstein@netcom.no)
// (C) 2000 Frederik Holljen (frederik.holljen@hig.no)
// (C) 2001 Peter Kelly (pmk@post.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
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
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSOM View's members of Range that read the geometry of what it holds, as
// Blink's give them: the border box quads of each element that it holds
// whole, outermost first, and the quads of the characters of each text that
// it holds in part or whole, each in the view and without the zoom.
//
// Upstream: third_party/blink/renderer/core/dom/range.cc
// Upstream: third_party/blink/renderer/core/dom/opaque_range.cc
// Upstream: third_party/blink/renderer/core/dom/document.cc

#include <algorithm>
#include <limits>
#include <vector>

#include "mitto/dom/document.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/dom/dom_rect_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/node.h"
#include "mitto/dom/opaque_range.h"
#include "mitto/dom/position.h"
#include "mitto/dom/range.h"
#include "mitto/dom/selection_template.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/text_geometry.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

// Document::AdjustQuadsForScrollAndAbsoluteZoom(): takes the zoom off quads
// of `layout_object`. The scroll offset is in the mapping already.
void AdjustQuadsForScrollAndAbsoluteZoom(const Document& document,
                                         std::vector<gfx::QuadF>& quads,
                                         const LayoutObject& layout_object) {
  if (!document.GetLayoutView()) {
    return;
  }
  for (gfx::QuadF& quad : quads) {
    AdjustForAbsoluteZoom::AdjustQuadMaybeExcludingCSSZoom(quad, layout_object);
  }
}

// ComputeTextQuads().
std::vector<gfx::QuadF> ComputeTextQuads(const Document& owner_document,
                                         const LayoutText& layout_text,
                                         uint32_t start_offset,
                                         uint32_t end_offset) {
  std::vector<gfx::QuadF> text_quads;
  AbsoluteQuadsForRange(layout_text, text_quads, start_offset, end_offset);
  AdjustQuadsForScrollAndAbsoluteZoom(owner_document, text_quads, layout_text);
  return text_quads;
}

// Range::GetBorderAndTextQuads(), of a range from `start_container` at
// `start_offset` to `end_container` at `end_offset`, whose nodes are from
// `first_node` up to `stop_node`.
std::vector<gfx::QuadF> GetBorderAndTextQuads(const Document& owner_document,
                                              Node& start_container,
                                              uint32_t start_offset,
                                              Node& end_container,
                                              uint32_t end_offset,
                                              Node* first_node,
                                              Node* stop_node) {
  std::vector<gfx::QuadF> quads;
  const auto add_text_quads = [&](const LayoutText& text, uint32_t start,
                                  uint32_t end) {
    const std::vector<gfx::QuadF> text_quads =
        ComputeTextQuads(owner_document, text, start, end);
    quads.insert(quads.end(), text_quads.begin(), text_quads.end());
  };

  // Stores the elements selected by the range.
  absl::flat_hash_set<const Node*> selected_elements;
  for (Node* node = first_node; node && node != stop_node;
       node = node->NextInTree(nullptr)) {
    if (!node->IsElementNode()) {
      continue;
    }
    const Node* const parent_node = node->ParentNode();
    if ((parent_node && selected_elements.contains(parent_node)) ||
        (!node->Contains(&start_container) &&
         !node->Contains(&end_container))) {
      selected_elements.insert(node);
    }
  }

  for (Node* node = first_node; node && node != stop_node;
       node = node->NextInTree(nullptr)) {
    if (node->IsElementNode()) {
      if (!selected_elements.contains(node) ||
          selected_elements.contains(node->ParentNode())) {
        continue;
      }
      const LayoutObject* const layout_object = node->GetLayoutObject();
      if (!layout_object) {
        continue;
      }
      std::vector<gfx::QuadF> element_quads;
      AbsoluteQuads(*layout_object, element_quads);
      AdjustQuadsForScrollAndAbsoluteZoom(owner_document, element_quads,
                                          *layout_object);
      quads.insert(quads.end(), element_quads.begin(), element_quads.end());
      continue;
    }

    if (!node->IsTextNode()) {
      continue;
    }
    const auto* const layout_text =
        DynamicTo<LayoutText>(node->GetLayoutObject());
    if (!layout_text) {
      continue;
    }

    // TODO(editing-dev): Offset in |LayoutText| doesn't match to DOM offset
    // when |text-transform| applied. We should map DOM offset to offset in
    // |LayouText| for |start_offset| and |end_offset|.
    const uint32_t start_in_node = node == &start_container ? start_offset : 0;
    const uint32_t end_in_node = node == &end_container
                                     ? end_offset
                                     : std::numeric_limits<uint32_t>::max();
    if (!layout_text->IsTextFragment()) {
      add_text_quads(*layout_text, start_in_node, end_in_node);
      continue;
    }

    // Handle ::first-letter
    const auto& remaining_part = *To<LayoutTextFragment>(layout_text);
    // As AssociatedLayoutObjectOf() gives it for the start of the node: the
    // letter's box, or that of the whole text once no letter is taken out.
    const auto& first_letter_part =
        remaining_part.IsRemainingTextLayoutObject()
            ? *To<LayoutTextFragment>(remaining_part.GetFirstLetterPart())
            : remaining_part;
    const uint32_t first_letter_length = first_letter_part.FragmentLength();
    const bool overlaps_with_first_letter =
        start_in_node < first_letter_length ||
        (start_in_node == first_letter_length && end_in_node == start_in_node);
    if (overlaps_with_first_letter) {
      add_text_quads(first_letter_part, start_in_node,
                     std::min(end_in_node, first_letter_length));
    }
    if (end_in_node > remaining_part.Start()) {
      const uint32_t start_in_remaining_part =
          std::max(start_in_node, remaining_part.Start()) -
          remaining_part.Start();
      // TODO(editing-dev): As we previously set |end_offset == UINT_MAX| as a
      // hacky support for |text-transform|, we need the same hack here.
      const uint32_t end_in_remaining_part =
          end_in_node == std::numeric_limits<uint32_t>::max()
              ? end_in_node
              : end_in_node - remaining_part.Start();
      add_text_quads(remaining_part, start_in_remaining_part,
                     end_in_remaining_part);
    }
  }
  return quads;
}

// The same of the Range that Blink's OpaqueRange makes of `range`.
std::vector<gfx::QuadF> GetBorderAndTextQuads(const EphemeralRange& range) {
  const Position& start = range.StartPosition();
  const Position& end = range.EndPosition();
  return GetBorderAndTextQuads(
      *start.GetDocument(), *start.ComputeContainerNode(),
      start.ComputeOffsetInContainerNode(), *end.ComputeContainerNode(),
      end.ComputeOffsetInContainerNode(), start.NodeAsRangeFirstNode(),
      end.NodeAsRangePastLastNode());
}

// The bounds of `quads` as Range::BoundingRect() has them.
gfx::RectF BoundingRectOf(const std::vector<gfx::QuadF>& quads) {
  gfx::RectF result;
  for (const gfx::QuadF& quad : quads) {
    result.Union(quad.BoundingBox());  // Skips empty rects.
  }

  // If all rects are empty, return the first rect.
  if (result.IsEmpty() && !quads.empty()) {
    return quads.front().BoundingBox();
  }

  return result;
}

}  // namespace

DOMRectList* Range::GetClientRects() const {
  owner_document_->UpdateStyleAndLayoutForRange(*this);
  if (const LayoutView* const view = owner_document_->GetLayoutView()) {
    ReportIfStandInLayout(*view, "Range.prototype.getClientRects");
  }
  return bindings::MakeGarbageCollected<DOMRectList>(GetBorderAndTextQuads(
      *owner_document_, *start_container_, start_offset_, *end_container_,
      end_offset_, FirstNode(), PastLastNode()));
}

DOMRect* Range::GetBoundingClientRect() const {
  const gfx::RectF rect = BoundingRect();
  if (const LayoutView* const view = owner_document_->GetLayoutView()) {
    ReportIfStandInLayout(*view, "Range.prototype.getBoundingClientRect");
  }
  return DOMRect::FromRectF(rect);
}

gfx::RectF Range::BoundingRect() const {
  const Node* const first_node = FirstNode();
  if (Collapsed() && first_node) {
    // DisplayLockUtilities::ScopedForcedUpdate, for the node.
    owner_document_->UpdateStyleAndLayoutForNode(*first_node);
  } else {
    owner_document_->UpdateStyleAndLayoutForRange(*this);
  }
  return BoundingRectOf(GetBorderAndTextQuads(
      *owner_document_, *start_container_, start_offset_, *end_container_,
      end_offset_, FirstNode(), PastLastNode()));
}

DOMRectList* OpaqueRange::GetClientRects() const {
  const EphemeralRange range = GetRangeForValue();
  if (const LayoutView* const view = owner_document_->GetLayoutView()) {
    ReportIfStandInLayout(*view, "OpaqueRange.prototype.getClientRects");
  }
  if (range.IsNull() || IsCollapsedInText(range)) {
    return bindings::MakeGarbageCollected<DOMRectList>();
  }
  return bindings::MakeGarbageCollected<DOMRectList>(
      GetBorderAndTextQuads(range));
}

DOMRect* OpaqueRange::GetBoundingClientRect() const {
  const EphemeralRange range = GetRangeForValue();
  if (const LayoutView* const view = owner_document_->GetLayoutView()) {
    ReportIfStandInLayout(*view, "OpaqueRange.prototype.getBoundingClientRect");
  }
  return DOMRect::FromRectF(range.IsNull()
                                ? gfx::RectF()
                                : BoundingRectOf(GetBorderAndTextQuads(range)));
}

}  // namespace mitto
