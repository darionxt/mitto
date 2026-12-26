// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/local_caret_rect.cc

#include "mitto/dom/local_caret_rect.h"

#include "base/notreached.h"
#include "mitto/dom/inline_box_position.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"

namespace mitto {

namespace {

// Returns a position suitable for ComputeInlineCaretPosition() to calculate a
// caret rect for: one inside an atomic inline goes beside it.
PositionInFlatTreeWithAffinity AdjustForInlineCaretPosition(
    const PositionInFlatTreeWithAffinity& position_with_affinity) {
  const PositionInFlatTree& position = position_with_affinity.GetPosition();
  const Node& node = *position.AnchorNode();
  switch (position.AnchorType()) {
    case PositionAnchorType::kAfterAnchor:
    case PositionAnchorType::kBeforeAnchor:
      return position_with_affinity;
    case PositionAnchorType::kAfterChildren:
      return PositionInFlatTreeWithAffinity(PositionInFlatTree::AfterNode(node),
                                            position_with_affinity.Affinity());
    case PositionAnchorType::kOffsetInAnchor: {
      const LayoutObject* const layout_object = node.GetLayoutObject();
      if (node.IsTextNode() || position.OffsetInContainerNode() ||
          !layout_object || layout_object->IsLayoutBlockFlow()) {
        return position_with_affinity;
      }
      return PositionInFlatTreeWithAffinity(
          PositionInFlatTree::BeforeNode(node),
          position_with_affinity.Affinity());
    }
  }
  NOTREACHED();
}

}  // namespace

LocalCaretRect LocalCaretRectOfPosition(
    const PositionInFlatTreeWithAffinity& position) {
  if (position.IsNull()) {
    return LocalCaretRect();
  }
  const LayoutObject* const layout_object =
      position.AnchorNode()->GetLayoutObject();
  if (!layout_object) {
    return LocalCaretRect();
  }

  const PositionInFlatTreeWithAffinity adjusted =
      ComputeInlineAdjustedPosition(position);
  if (adjusted.IsNotNull()) {
    const InlineCaretPosition caret_position = ComputeInlineCaretPosition(
        ToPositionInDomTree(AdjustForInlineCaretPosition(adjusted)));
    if (caret_position.IsNotNull()) {
      return ComputeLocalCaretRect(caret_position);
    }
  }
  return {layout_object,
          LocalCaretRectOf(*layout_object,
                           position.GetPosition().ComputeEditingOffset())};
}

gfx::Rect AbsoluteCaretBoundsOf(
    const PositionInFlatTreeWithAffinity& position) {
  const LocalCaretRect caret_rect = LocalCaretRectOfPosition(position);
  if (caret_rect.IsEmpty()) {
    return gfx::Rect();
  }
  return gfx::ToEnclosingRect(
      LocalRectToAbsoluteQuad(*caret_rect.layout_object, caret_rect.rect)
          .BoundingBox());
}

}  // namespace mitto
