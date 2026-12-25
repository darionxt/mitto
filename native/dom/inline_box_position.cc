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
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/inline_box_position.cc

#include "mitto/dom/inline_box_position.h"

#include "base/check.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

namespace {

constexpr int kBlockFlowAdjustmentMaxRecursionDepth = 256;

// The place that `move` stops at, from `position` on.
PositionInFlatTree RepeatUntilEquivalent(
    PositionInFlatTree position,
    PositionInFlatTree (*move)(const PositionInFlatTree&,
                               EditingBoundaryCrossingRule)) {
  PositionInFlatTree last_position;
  while (!position.IsEquivalent(last_position)) {
    last_position = position;
    position = move(position, EditingBoundaryCrossingRule::kCanCross);
  }
  return position;
}

const LayoutObject& GetLayoutObjectSkippingShadowRoot(
    const PositionInFlatTree& position) {
  const Node& anchor_node = *position.AnchorNode();
  const LayoutObject* const result =
      anchor_node.IsShadowRoot() ? static_cast<const ShadowRoot&>(anchor_node)
                                       .Host()
                                       ->GetLayoutObject()
                                 : anchor_node.GetLayoutObject();
  DCHECK(result);
  return *result;
}

PositionInFlatTreeWithAffinity ComputeInlineAdjustedPosition(
    const PositionInFlatTreeWithAffinity& position,
    int recursion_depth);

PositionInFlatTreeWithAffinity AdjustBlockFlowPositionToInline(
    const PositionInFlatTree& position,
    int recursion_depth) {
  if (recursion_depth >= kBlockFlowAdjustmentMaxRecursionDepth) {
    // TODO(editing-dev): This function enters infinite recursion in some cases.
    // Find the root cause and fix it. See https://crbug.com/857266
    return PositionInFlatTreeWithAffinity();
  }

  // Try a visually equivalent position with possibly opposite editability. This
  // helps in case |position| is in an editable block but surrounded by
  // non-editable positions. It acts to negate the logic at the beginning of
  // |LayoutObject::CreatePositionWithAffinity()|.
  const PositionInFlatTree downstream_equivalent =
      RepeatUntilEquivalent(position, MostForwardCaretPosition);
  DCHECK(downstream_equivalent.IsNotNull());
  if (downstream_equivalent != position &&
      downstream_equivalent.AnchorNode()->GetLayoutObject()) {
    return ComputeInlineAdjustedPosition(
        PositionInFlatTreeWithAffinity(downstream_equivalent,
                                       TextAffinity::kUpstream),
        recursion_depth + 1);
  }
  const PositionInFlatTree upstream_equivalent =
      RepeatUntilEquivalent(position, MostBackwardCaretPosition);
  DCHECK(upstream_equivalent.IsNotNull());
  if (upstream_equivalent == position ||
      !upstream_equivalent.AnchorNode()->GetLayoutObject()) {
    return PositionInFlatTreeWithAffinity();
  }

  return ComputeInlineAdjustedPosition(
      PositionInFlatTreeWithAffinity(upstream_equivalent,
                                     TextAffinity::kUpstream),
      recursion_depth + 1);
}

PositionInFlatTreeWithAffinity ComputeInlineAdjustedPosition(
    const PositionInFlatTreeWithAffinity& position,
    int recursion_depth) {
  const LayoutObject& layout_object =
      GetLayoutObjectSkippingShadowRoot(position.GetPosition());

  if (layout_object.IsText()) {
    return position;
  }

  if (position.GetPosition().IsBeforeAnchor() ||
      position.GetPosition().IsAfterAnchor()) {
    if (layout_object.IsInInlineFormattingContext()) {
      if (!layout_object.IsInline()) {
        // BeforeNode(<object>) reaches here[1].
        // [1]  editing/return-with-object-element.html
        return PositionInFlatTreeWithAffinity();
      }
      return position;
    }
    // Note: |InlineBoxPosition| supports only LayoutText and atomic inline.
    if (layout_object.IsAtomicInline()) {
      return position;
    }
  }

  // We perform block flow adjustment first, so that we can move into an inline
  // block when needed instead of stopping at its boundary as if it is a
  // replaced element.
  if (layout_object.IsLayoutBlockFlow() &&
      CanHaveChildrenForEditing(*position.AnchorNode()) &&
      HasRenderedNonAnonymousDescendantsWithHeight(layout_object)) {
    return AdjustBlockFlowPositionToInline(position.GetPosition(),
                                           recursion_depth);
  }

  if (!layout_object.IsAtomicInline()) {
    return PositionInFlatTreeWithAffinity();
  }
  return position;
}

}  // namespace

PositionInFlatTreeWithAffinity ComputeInlineAdjustedPosition(
    const PositionInFlatTreeWithAffinity& position) {
  return ComputeInlineAdjustedPosition(position, /*recursion_depth=*/0);
}

}  // namespace mitto
