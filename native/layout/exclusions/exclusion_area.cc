// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/exclusions/exclusion_area.h"

#include <utility>

namespace mitto {

ExclusionArea::ExclusionArea(
    const BfcRect& rect,
    EFloat type,
    Kind kind,
    std::unique_ptr<const ExclusionShapeData> shape_data)
    : rect(rect), type(type), kind(kind), shape_data(std::move(shape_data)) {}

ExclusionArea::~ExclusionArea() = default;

// static
scoped_refptr<const ExclusionArea> ExclusionArea::Create(
    const BfcRect& rect,
    EFloat type,
    std::unique_ptr<const ExclusionShapeData> shape_data) {
  return base::AdoptRef(
      new ExclusionArea(rect, type, kFloat, std::move(shape_data)));
}

// static
scoped_refptr<const ExclusionArea> ExclusionArea::CreateForInitialLetterBox(
    const BfcRect& rect,
    EFloat type) {
  return base::AdoptRef(
      new ExclusionArea(rect, type, kInitialLetterBox, nullptr));
}

scoped_refptr<const ExclusionArea> ExclusionArea::CopyWithOffset(
    const BfcDelta& offset_delta) const {
  if (!offset_delta.line_offset_delta && !offset_delta.block_offset_delta) {
    return base::WrapRefCounted(this);
  }

  BfcRect new_rect = rect;
  new_rect.start_offset += offset_delta;
  new_rect.end_offset += offset_delta;

  return base::AdoptRef(new ExclusionArea(
      new_rect, type, kind,
      shape_data ? std::make_unique<ExclusionShapeData>(*shape_data)
                 : nullptr));
}

bool ExclusionArea::operator==(const ExclusionArea& other) const {
  return type == other.type && kind == other.kind && rect == other.rect &&
         shape_data == other.shape_data;
}

ShapeExclusions::ShapeExclusions() = default;
ShapeExclusions::ShapeExclusions(const ShapeExclusions& other)
    : line_left_shapes(other.line_left_shapes),
      line_right_shapes(other.line_right_shapes) {}
ShapeExclusions::~ShapeExclusions() = default;

}  // namespace mitto
