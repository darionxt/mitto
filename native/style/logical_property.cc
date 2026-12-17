// Copyright 2019 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_direction_aware_resolver.cc
// Upstream: third_party/blink/renderer/platform/text/writing_direction_mode.cc

#include "mitto/style/logical_property.h"

#include <stddef.h>

#include <array>

#include "base/check.h"
#include "base/notreached.h"

namespace mitto {

namespace {

using Side = CssLogicalResolver;

constexpr size_t kGroupCount =
    static_cast<size_t>(CssLogicalGroup::kBorder) + 1;
constexpr size_t kSideCount = static_cast<size_t>(Side::kHorizontal) + 1;

using PhysicalProperties =
    std::array<std::array<CssPropertyId, kSideCount>, kGroupCount>;

PhysicalProperties FindPhysicalProperties() {
  PhysicalProperties properties;
  for (std::array<CssPropertyId, kSideCount>& group : properties) {
    group.fill(CssPropertyId::kInvalid);
  }
  for (int number = kFirstCssPropertyId; number <= kLastCssPropertyId;
       ++number) {
    const CssPropertyId id = static_cast<CssPropertyId>(number);
    const CssProperty& property = CssProperty::Get(id);
    if (property.logical_group != CssLogicalGroup::kNone &&
        !property.IsLogical()) {
      properties[static_cast<size_t>(property.logical_group)]
                [static_cast<size_t>(property.logical_resolver)] = id;
    }
  }
  // These two name no group.
  std::array<CssPropertyId, kSideCount>& intrinsic_size =
      properties[static_cast<size_t>(CssLogicalGroup::kContainIntrinsicSize)];
  intrinsic_size[static_cast<size_t>(Side::kHorizontal)] =
      CssPropertyId::kContainIntrinsicWidth;
  intrinsic_size[static_cast<size_t>(Side::kVertical)] =
      CssPropertyId::kContainIntrinsicHeight;
  return properties;
}

Side PhysicalSide(Side side,
                  WritingMode writing_mode,
                  TextDirection direction) {
  // By writing mode.
  using Sides = std::array<Side, 5>;
  static constexpr Sides kInlineStart = {Side::kLeft, Side::kTop, Side::kTop,
                                         Side::kTop, Side::kBottom};
  static constexpr Sides kInlineEnd = {
      Side::kRight, Side::kBottom, Side::kBottom, Side::kBottom, Side::kTop};
  static constexpr Sides kBlockStart = {Side::kTop, Side::kRight, Side::kLeft,
                                        Side::kRight, Side::kLeft};
  static constexpr Sides kBlockEnd = {Side::kBottom, Side::kLeft, Side::kRight,
                                      Side::kLeft, Side::kRight};
  static constexpr Sides kStartStart = {Side::kTopLeft, Side::kTopRight,
                                        Side::kTopLeft, Side::kTopRight,
                                        Side::kBottomLeft};
  static constexpr Sides kStartEnd = {Side::kTopRight, Side::kBottomRight,
                                      Side::kBottomLeft, Side::kBottomRight,
                                      Side::kTopLeft};
  static constexpr Sides kEndStart = {Side::kBottomLeft, Side::kTopLeft,
                                      Side::kTopRight, Side::kTopLeft,
                                      Side::kBottomRight};
  static constexpr Sides kEndEnd = {Side::kBottomRight, Side::kBottomLeft,
                                    Side::kBottomRight, Side::kBottomLeft,
                                    Side::kTopRight};
  const size_t mode = static_cast<size_t>(writing_mode);
  const bool is_ltr = IsLtr(direction);
  switch (side) {
    case Side::kInline:
      return IsHorizontalWritingMode(writing_mode) ? Side::kHorizontal
                                                   : Side::kVertical;
    case Side::kBlock:
      return IsHorizontalWritingMode(writing_mode) ? Side::kVertical
                                                   : Side::kHorizontal;
    case Side::kInlineStart:
      return (is_ltr ? kInlineStart : kInlineEnd)[mode];
    case Side::kInlineEnd:
      return (is_ltr ? kInlineEnd : kInlineStart)[mode];
    case Side::kBlockStart:
      return kBlockStart[mode];
    case Side::kBlockEnd:
      return kBlockEnd[mode];
    case Side::kStartStart:
      return (is_ltr ? kStartStart : kStartEnd)[mode];
    case Side::kStartEnd:
      return (is_ltr ? kStartEnd : kStartStart)[mode];
    case Side::kEndStart:
      return (is_ltr ? kEndStart : kEndEnd)[mode];
    case Side::kEndEnd:
      return (is_ltr ? kEndEnd : kEndStart)[mode];
    default:
      NOTREACHED();
  }
}

}  // namespace

CssPropertyId ResolveSurrogate(const CssProperty& surrogate,
                               WritingMode writing_mode,
                               TextDirection direction) {
  DCHECK(surrogate.Has(CssProperty::kSurrogate));
  if (surrogate.logical_group == CssLogicalGroup::kNone) {
    return surrogate.surrogate_for;
  }
  static const PhysicalProperties properties = FindPhysicalProperties();
  const CssPropertyId physical =
      properties[static_cast<size_t>(surrogate.logical_group)]
                [static_cast<size_t>(PhysicalSide(surrogate.logical_resolver,
                                                  writing_mode, direction))];
  DCHECK(physical != CssPropertyId::kInvalid);
  return physical;
}

}  // namespace mitto
