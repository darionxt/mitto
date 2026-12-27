// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2004 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
//               (http://www.torchmobile.com/)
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
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2012 Digia Plc. and/or its subsidiary(-ies)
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

#include "mitto/dom/target_visibility.h"

#include "mitto/dom/frame_places.h"
#include "mitto/dom/node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/filter_rects.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// EffectPaintPropertyNode::HasRealEffects(), of the nodes that `object` has.
bool HasRealEffects(const LayoutObject& object) {
  if (!object.IsSVGChild() && !HasLayer(object)) {
    return false;
  }
  const ComputedStyle& style = object.Style();
  return style.HasOpacity() || style.HasBlendMode() || HasReflection(object) ||
         HasFilterEffect(object, style.Filter()) ||
         HasFilterEffect(object, style.BackdropFilter());
}

// LayoutObject::HasDistortingVisualEffects().
bool HasDistortingVisualEffects(const LayoutObject& target,
                                const LayoutView& root_view,
                                PaintProperties& paint_properties) {
  // LayoutObject::EnclosingLayer().
  const LayoutObject* layer_object = &target;
  while (!HasLayer(*layer_object)) {
    layer_object = layer_object->Parent();
  }

  // No filters, no blends, no opacity < 100%.
  const LayoutObject* object = layer_object;
  while (object) {
    if (HasRealEffects(*object)) {
      return true;
    }
    if (object == &root_view) {
      break;
    }
    const auto* const view = DynamicTo<LayoutView>(object);
    object = view ? OwnerLayoutBox(*view) : object->Parent();
  }

  // The only allowed transforms are 2D translation and proportional up-scaling.
  return !paint_properties.IsOnlyMovedOrEnlargedIn(*layer_object, root_view);
}

}  // namespace

bool IsTargetVisible(const LayoutObject& target,
                     const gfx::RectF& rect,
                     FramePlaces& places) {
  PaintProperties& paint_properties = places.GetPaintProperties();
  const LayoutView* const root_view = FramePlaces::LocalRootView(target);
  if (!root_view || !places.IsGuaranteedNotOccluded(*root_view) ||
      HasDistortingVisualEffects(target, *root_view, paint_properties)) {
    return false;
  }

  // LayoutObject::HitTestForOcclusion() and
  // EventHandler::HitTestResultAtLocation().
  PhysicalRect hit_rect = PhysicalRect::FastAndLossyFromRectF(rect);
  if (target.View() != root_view) {
    hit_rect = PhysicalRect::EnclosingRect(
        paint_properties.ViewToAncestorViewTransform(*target.View(), *root_view)
            .MapRect(gfx::RectF(hit_rect)));
  }
  const HitTestLocation location(hit_rect);
  HitTestResult result(
      HitTestRequest(HitTestRequest::kIgnorePointerEventsNone |
                         HitTestRequest::kReadOnly |
                         HitTestRequest::kIgnoreClipping |
                         HitTestRequest::kIgnoreZeroOpacityObjects |
                         HitTestRequest::kHitTestVisualOverflow |
                         HitTestRequest::kAllowChildFrameContent,
                     &target, places.GetInkOverflow(), paint_properties),
      location);
  HitTestView(*root_view, location, result);

  // TODO(layout-dev): This should hit-test the intersection rect, not the
  // target rect; it's not helpful to know that the portion of the target that
  // is clipped is also occluded.
  const Node* const hit_node = result.InnerNode();
  return !hit_node || hit_node == target.GetNode() ||
         (target.IsLayoutInline() &&
          target.GetNode()->IsInclusiveAncestorOf(*hit_node));
}

}  // namespace mitto
