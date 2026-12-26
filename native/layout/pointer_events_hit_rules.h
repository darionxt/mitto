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
// What of a box of SVG a hit test hits, by the box's `pointer-events`.
//
// Upstream: third_party/blink/renderer/core/layout/pointer_events_hit_rules.h
// Upstream: third_party/blink/renderer/core/layout/pointer_events_hit_rules.cc

#ifndef MITTO_LAYOUT_POINTER_EVENTS_HIT_RULES_H_
#define MITTO_LAYOUT_POINTER_EVENTS_HIT_RULES_H_

#include "mitto/css/computed_style_base_constants.h"

namespace mitto {

class HitTestRequest;

// Blink's rules of an image are those of a text.
enum class SvgHitTesting {
  kGeometry,
  kText,
};

struct PointerEventsHitRules {
  bool require_visible = false;
  bool require_fill = false;
  bool require_stroke = false;
  bool can_hit_stroke = false;
  bool can_hit_fill = false;
  bool can_hit_bounding_box = false;
};

PointerEventsHitRules PointerEventsHitRulesFor(SvgHitTesting hit_testing,
                                               const HitTestRequest& request,
                                               EPointerEvents pointer_events);

}  // namespace mitto

#endif  // MITTO_LAYOUT_POINTER_EVENTS_HIT_RULES_H_
