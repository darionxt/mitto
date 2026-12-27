// Copyright 2016 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc.
//               All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2003, 2006, 2007, 2009 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_inline.cc
// Upstream: third_party/blink/renderer/core/paint/clip_path_clipper.cc
// Upstream: third_party/blink/renderer/core/paint/geometry_box_utils.cc

#include "mitto/layout/clip_path_clipper.h"

#include <optional>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/geometry/contoured_rect.h"
#include "mitto/geometry/infinite_int_rect.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/path.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/contoured_border_geometry.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/basic_shape_path.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "ui/gfx/geometry/outsets_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

PhysicalRect BorderBoxRect(const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    // If the box is fragment-less return an empty box.
    if (!box->PhysicalFragmentCount()) {
      return PhysicalRect();
    }
    return PhysicalBorderBoxRect(*box);
  }

  // The spec doesn't say what to do if there are multiple lines. Gecko uses the
  // first fragment in that case. We'll do the same here.
  // See: https://crbug.com/641907
  const auto& layout_inline = To<LayoutInline>(object);
  if (layout_inline.IsInInlineFormattingContext()) {
    InlineCursor cursor;
    cursor.MoveTo(layout_inline);
    if (cursor) {
      return cursor.Current().RectInContainerFragment();
    }
  }
  return PhysicalRect();
}

// LayoutBox::ContentLogicalWidth() of the block that holds an inline box.
LayoutUnit ContainingBlockContentInlineSize(const LayoutInline& inline_box) {
  const LayoutBox& container = *inline_box.ContainingBlock();
  const PhysicalSize size = PhysicalContentBoxRect(container).size;
  return container.Style().IsHorizontalWritingMode() ? size.width : size.height;
}

PhysicalBoxStrut BorderOutsets(const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    return box->BorderOutsets();
  }
  const ComputedStyle& style = object.Style();
  return {LayoutUnit(style.BorderTopWidth()),
          LayoutUnit(style.BorderRightWidth()),
          LayoutUnit(style.BorderBottomWidth()),
          LayoutUnit(style.BorderLeftWidth())};
}

PhysicalBoxStrut PaddingOutsets(const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    return box->PaddingOutsets();
  }
  const ComputedStyle& style = object.Style();
  const LayoutUnit percentage_size =
      ContainingBlockContentInlineSize(To<LayoutInline>(object));
  return {MinimumValueForLength(style.PaddingTop(), percentage_size),
          MinimumValueForLength(style.PaddingRight(), percentage_size),
          MinimumValueForLength(style.PaddingBottom(), percentage_size),
          MinimumValueForLength(style.PaddingLeft(), percentage_size)};
}

PhysicalBoxStrut MarginOutsets(const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object)) {
    return box->PhysicalFragmentCount() ? box->GetPhysicalFragment(0)->Margins()
                                        : PhysicalBoxStrut();
  }
  const ComputedStyle& style = object.Style();
  const LayoutUnit percentage_size =
      ContainingBlockContentInlineSize(To<LayoutInline>(object));
  const auto compute_margin = [&](const Length& margin) -> LayoutUnit {
    if (margin.IsFixed()) {
      return LayoutUnit(margin.Pixels());
    }
    if (margin.IsPercent() || margin.IsCalculated()) {
      return MinimumValueForLength(margin, percentage_size);
    }
    return LayoutUnit();
  };
  return {
      compute_margin(style.MarginTop()), compute_margin(style.MarginRight()),
      compute_margin(style.MarginBottom()), compute_margin(style.MarginLeft())};
}

// GeometryBoxUtils::ReferenceBoxBorderBoxOutsets().
PhysicalBoxStrut ReferenceBoxBorderBoxOutsets(
    CssValueId geometry_box,
    const LayoutBoxModelObject& object) {
  switch (geometry_box) {
    case CssValueId::kPaddingBox:
      return -BorderOutsets(object);
    case CssValueId::kContentBox:
    case CssValueId::kFillBox:
      return -(BorderOutsets(object) + PaddingOutsets(object));
    case CssValueId::kMarginBox:
      return MarginOutsets(object);
    case CssValueId::kBorderBox:
    case CssValueId::kStrokeBox:
    case CssValueId::kViewBox:
      return PhysicalBoxStrut();
    default:
      NOTREACHED();
  }
}

// ClipPathClipper::RoundedReferenceBox().
ContouredRect RoundedReferenceBox(CssValueId geometry_box,
                                  const LayoutBoxModelObject& object) {
  ContouredRect contoured_border_box_rect =
      ContouredBorder(object.Style(), BorderBoxRect(object));
  const gfx::OutsetsF outsets(
      ReferenceBoxBorderBoxOutsets(geometry_box, object));
  if (geometry_box == CssValueId::kMarginBox) {
    contoured_border_box_rect.OutsetWithCornerCorrection(outsets);
  } else {
    contoured_border_box_rect.Outset(outsets);
  }
  return contoured_border_box_rect;
}

// ClipPathClipper::LocalReferenceBox().
gfx::RectF LocalReferenceBox(CssValueId geometry_box,
                             const LayoutBoxModelObject& object) {
  PhysicalRect reference_box = BorderBoxRect(object);
  reference_box.Expand(ReferenceBoxBorderBoxOutsets(geometry_box, object));
  return gfx::RectF(reference_box);
}

// The box of `clip_path`: the one that it is, or the one after a shape, which
// the computed value leaves out where it is border-box.
CssValueId GeometryBoxOf(const CssValueList& clip_path) {
  const auto* const box = DynamicTo<CssIdentifierValue>(&clip_path.Last());
  return box ? box->value_id() : CssValueId::kBorderBox;
}

bool IsGeometryBoxAlone(const CssValueList& clip_path) {
  return clip_path.size() == 1 && IsA<CssIdentifierValue>(clip_path.Last());
}

}  // namespace

std::optional<gfx::RectF> LocalClipPathBoundingBox(
    const LayoutBoxModelObject& object) {
  const auto* const list = DynamicTo<CssValueList>(object.Style().ClipPath());
  if (!list) {
    return std::nullopt;
  }
  gfx::RectF reference_box = LocalReferenceBox(GeometryBoxOf(*list), object);
  if (IsGeometryBoxAlone(*list)) {
    reference_box.Intersect(gfx::RectF(InfiniteIntRect()));
    return reference_box;
  }
  const std::optional<Path> path = GetBasicShapePath(
      list->First(), reference_box, object.Style().EffectiveZoom());
  if (!path) {
    return std::nullopt;
  }
  gfx::RectF bounding_box = path->BoundingRect();
  // It also puts an empty one at the origin.
  bounding_box.Intersect(gfx::RectF(InfiniteIntRect()));
  return bounding_box;
}

bool HitTestClipPath(const LayoutBoxModelObject& object,
                     const HitTestLocation& location) {
  const CssValue* const clip_path = object.Style().ClipPath();
  DCHECK(clip_path);
  // A url() alone, or in a list with a box.
  const auto* const list = DynamicTo<CssValueList>(clip_path);
  if (!list) {
    return true;
  }

  const CssValueId geometry_box = GeometryBoxOf(*list);
  if (IsGeometryBoxAlone(*list)) {
    return location.Intersects(RoundedReferenceBox(geometry_box, object));
  }

  const std::optional<Path> path =
      GetBasicShapePath(list->First(), LocalReferenceBox(geometry_box, object),
                        object.Style().EffectiveZoom());
  return !path || location.Intersects(*path);
}

}  // namespace mitto
