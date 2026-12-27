// Copyright (C) 2007 Rob Buis <buis@kde.org>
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
// aint with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/layout/pointer_events_hit_rules.cc

#include "mitto/layout/pointer_events_hit_rules.h"

#include "mitto/layout/hit_test_request.h"

namespace mitto {

namespace {

constexpr PointerEventsHitRules kFillAndStroke = {
    .can_hit_stroke = true,
    .can_hit_fill = true,
};
constexpr PointerEventsHitRules kVisibleFillAndStroke = {
    .require_visible = true,
    .can_hit_stroke = true,
    .can_hit_fill = true,
};

}  // namespace

PointerEventsHitRules PointerEventsHitRulesFor(SvgHitTesting hit_testing,
                                               const HitTestRequest& request,
                                               EPointerEvents pointer_events) {
  if (request.SvgClipContent()) {
    pointer_events = EPointerEvents::kFill;
  }

  const bool is_geometry = hit_testing == SvgHitTesting::kGeometry;
  switch (pointer_events) {
    case EPointerEvents::kBoundingBox:
      return {.can_hit_bounding_box = true};
    case EPointerEvents::kVisiblepainted:
    case EPointerEvents::kAuto:  // "auto" is like "visiblePainted" when in
                                 // SVG content
      return {.require_visible = true,
              .require_fill = true,
              .require_stroke = true,
              .can_hit_stroke = true,
              .can_hit_fill = true};
    case EPointerEvents::kVisible:
      return kVisibleFillAndStroke;
    case EPointerEvents::kVisiblefill:
      return is_geometry ? PointerEventsHitRules{.require_visible = true,
                                                 .can_hit_fill = true}
                         : kVisibleFillAndStroke;
    case EPointerEvents::kVisiblestroke:
      return is_geometry ? PointerEventsHitRules{.require_visible = true,
                                                 .can_hit_stroke = true}
                         : kVisibleFillAndStroke;
    case EPointerEvents::kPainted:
      return {.require_fill = true,
              .require_stroke = true,
              .can_hit_stroke = true,
              .can_hit_fill = true};
    case EPointerEvents::kAll:
      return kFillAndStroke;
    case EPointerEvents::kFill:
      return is_geometry ? PointerEventsHitRules{.can_hit_fill = true}
                         : kFillAndStroke;
    case EPointerEvents::kStroke:
      return is_geometry ? PointerEventsHitRules{.can_hit_stroke = true}
                         : kFillAndStroke;
    case EPointerEvents::kNone:
      return {};
  }
}

}  // namespace mitto
