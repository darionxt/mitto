// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What one float, or one initial letter, keeps lines and other floats out of.
//
// These are reference counted and const, as the exclusion spaces of many
// layouts share them.
//
// Upstream: third_party/blink/renderer/core/layout/exclusions/exclusion_area.h
// Upstream: third_party/blink/renderer/core/layout/exclusions/exclusion_area.cc
// Upstream: third_party/blink/renderer/core/layout/exclusions/shape_exclusions.h

#ifndef MITTO_LAYOUT_EXCLUSIONS_EXCLUSION_AREA_H_
#define MITTO_LAYOUT_EXCLUSIONS_EXCLUSION_AREA_H_

#include <memory>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/bfc_rect.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/shapes/shape.h"

namespace mitto {

// The shape of a float, and where it is in the margin box. The struts are line
// relative.
struct ExclusionShapeData {
  scoped_refptr<const Shape> shape;
  BoxStrut margins;
  BoxStrut shape_insets;
};

// Struct that represents an exclusion for float and initial letter box.
struct ExclusionArea : public base::RefCounted<ExclusionArea> {
  REQUIRE_ADOPTION_FOR_REFCOUNTED_TYPE();

  enum Kind {
    kFloat,
    kInitialLetterBox,
  };

  static scoped_refptr<const ExclusionArea> Create(
      const BfcRect& rect,
      EFloat type,
      std::unique_ptr<const ExclusionShapeData> shape_data = nullptr);

  static scoped_refptr<const ExclusionArea> CreateForInitialLetterBox(
      const BfcRect& rect,
      EFloat type);

  scoped_refptr<const ExclusionArea> CopyWithOffset(
      const BfcDelta& offset_delta) const;

  bool IsForInitialLetterBox() const { return kind == kInitialLetterBox; }

  bool operator==(const ExclusionArea& other) const;

  const BfcRect rect;
  const EFloat type;
  const Kind kind;
  // The exclusion space that this is added to writes it, as an exclusion is
  // only used again where it has the same value.
  mutable bool is_past_other_exclusions = false;
  const std::unique_ptr<const ExclusionShapeData> shape_data;

 private:
  friend class base::RefCounted<ExclusionArea>;

  ExclusionArea(const BfcRect& rect,
                EFloat type,
                Kind kind,
                std::unique_ptr<const ExclusionShapeData> shape_data);
  ~ExclusionArea();
};

using ExclusionAreas = std::vector<scoped_refptr<const ExclusionArea>>;

// The exclusions beside an opportunity of which one or more have a shape. As
// shapes are relatively uncommon these are apart, and there only when
// necessary.
//
// A Shelf within the exclusion space has one, and a LayoutOpportunity. Outside
// these classes normal code shouldn't interact with this class.
struct ShapeExclusions : public base::RefCounted<ShapeExclusions> {
  ShapeExclusions();
  ShapeExclusions(const ShapeExclusions&);
  ShapeExclusions& operator=(const ShapeExclusions&) = delete;

  ExclusionAreas line_left_shapes;
  ExclusionAreas line_right_shapes;

 private:
  friend class base::RefCounted<ShapeExclusions>;
  ~ShapeExclusions();
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_EXCLUSIONS_EXCLUSION_AREA_H_
