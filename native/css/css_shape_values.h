// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
// OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
// TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
// SUCH DAMAGE.
//
// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values of the shapes of clip-path, shape-outside, offset-path and their
// like: https://drafts.csswg.org/css-shapes/#basic-shape-functions
//
// Upstream: third_party/blink/renderer/core/css/css_basic_shape_values.h
// Upstream: third_party/blink/renderer/core/css/css_path_value.h
// Upstream: third_party/blink/renderer/core/css/css_ray_value.h
// Upstream: third_party/blink/renderer/core/css/css_shape_value.h

#ifndef MITTO_CSS_CSS_SHAPE_VALUES_H_
#define MITTO_CSS_CSS_SHAPE_VALUES_H_

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/svg_path.h"
#include "mitto/css/wind_rule.h"

namespace mitto {

// The center of a shape, or a point of it. Both are null where none is given.
struct CssPosition {
  bool operator==(const CssPosition& other) const;

  // Whether a shape says that its center is here.
  bool IsExplicit() const { return x && !is_implied; }

  scoped_refptr<const CssValue> x;
  scoped_refptr<const CssValue> y;
  // Of a center that an animation makes of shapes without one: each of them
  // counts as one at 50% 50%, so that two add up to 100% 100%, and the text
  // still has none.
  bool is_implied = false;
};

class CssCircleValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kCircle;
  }

  // `radius` may be null.
  CssCircleValue(scoped_refptr<const CssValue> radius, CssPosition center);

  const CssValue* Radius() const { return radius_.get(); }
  const CssPosition& Center() const { return center_; }

  std::u16string CssText() const override;

 private:
  ~CssCircleValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> radius_;
  const CssPosition center_;
};

class CssEllipseValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kEllipse;
  }

  // The radii are both null or neither is.
  CssEllipseValue(scoped_refptr<const CssValue> radius_x,
                  scoped_refptr<const CssValue> radius_y,
                  CssPosition center);

  const CssValue* RadiusX() const { return radius_x_.get(); }
  const CssValue* RadiusY() const { return radius_y_.get(); }
  const CssPosition& Center() const { return center_; }

  std::u16string CssText() const override;

 private:
  ~CssEllipseValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> radius_x_;
  const scoped_refptr<const CssValue> radius_y_;
  const CssPosition center_;
};

class CssPolygonValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kPolygon;
  }

  // `rounding_radius` may be null.
  CssPolygonValue(WindRule wind_rule,
                  scoped_refptr<const CssPrimitiveValue> rounding_radius,
                  std::vector<CssPosition> points);

  WindRule wind_rule() const { return wind_rule_; }
  const CssPrimitiveValue* RoundingRadius() const {
    return rounding_radius_.get();
  }
  const std::vector<CssPosition>& Points() const { return points_; }

  std::u16string CssText() const override;

 private:
  ~CssPolygonValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const WindRule wind_rule_;
  const scoped_refptr<const CssPrimitiveValue> rounding_radius_;
  const std::vector<CssPosition> points_;
};

// inset(), rect() and xywh(), which are all rectangles with corners.
class CssRectangleValue final : public CssValue {
 public:
  enum class Function { kInset, kRect, kXywh };

  // From the top left corner on, the horizontal radius first.
  using Radii = std::array<scoped_refptr<const CssValuePair>, 4>;

  static bool Is(const CssValue& value) {
    return value.type() == Type::kRectangle;
  }

  // `values` are the four sides from the top on, or x, y, width and height.
  CssRectangleValue(Function function,
                    std::array<scoped_refptr<const CssValue>, 4> values,
                    std::optional<Radii> radii);

  Function function() const { return function_; }
  const CssValue& Item(size_t index) const { return *values_[index]; }
  const std::optional<Radii>& radii() const { return radii_; }

  std::u16string CssText() const override;

 private:
  ~CssRectangleValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const Function function_;
  const std::array<scoped_refptr<const CssValue>, 4> values_;
  const std::optional<Radii> radii_;
};

// path()
class CssPathValue final : public CssValue {
 public:
  // Which commands the text has: those of the path, or absolute ones, as in a
  // computed value.
  enum class Serialization { kAsGiven, kAbsolute };

  static bool Is(const CssValue& value) { return value.type() == Type::kPath; }

  explicit CssPathValue(SvgPath path,
                        WindRule wind_rule = WindRule::kNonZero,
                        Serialization serialization = Serialization::kAsGiven);

  const SvgPath& path() const { return path_; }
  WindRule wind_rule() const { return wind_rule_; }

  std::u16string CssText() const override;

 private:
  ~CssPathValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const SvgPath path_;
  const WindRule wind_rule_;
  const Serialization serialization_;
};

// https://drafts.csswg.org/css-shapes-2/#typedef-shape-command
struct CssShapeCommand {
  struct ControlPoint {
    // start, end or origin: what the point is relative to.
    CssValueId origin = CssValueId::kInvalid;
    scoped_refptr<const CssValuePair> point;

    bool operator==(const ControlPoint& other) const;
  };

  struct Arc {
    scoped_refptr<const CssPrimitiveValue> angle;
    scoped_refptr<const CssValuePair> radius;
    // Null, or what an arc on its way between one radius for both directions
    // and two radii has on top of both. As in Blink, the text leaves it out.
    scoped_refptr<const CssPrimitiveValue> added_radius;
    bool is_large = false;
    bool is_clockwise = false;

    bool operator==(const Arc& other) const;
  };

  CssShapeCommand();
  CssShapeCommand(const CssShapeCommand&);
  CssShapeCommand& operator=(const CssShapeCommand&);
  ~CssShapeCommand();

  bool operator==(const CssShapeCommand& other) const;

  std::u16string CssText() const;

  SvgPathCommand type = SvgPathCommand::kClosePath;
  // Null for `close`.
  scoped_refptr<const CssValue> end_point;
  // The one or two of a curve, or none.
  std::vector<ControlPoint> control_points;
  // An arc's alone.
  Arc arc;
};

// shape()
class CssShapeValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) { return value.type() == Type::kShape; }

  // Whether the value stands for the shape that a style has, a StyleShape in
  // Blink.
  enum class Phase { kDeclared, kComputed };

  CssShapeValue(WindRule wind_rule,
                scoped_refptr<const CssValuePair> origin,
                std::vector<CssShapeCommand> commands,
                Phase phase = Phase::kDeclared);

  WindRule wind_rule() const { return wind_rule_; }
  const CssValuePair& Origin() const { return *origin_; }
  const std::vector<CssShapeCommand>& Commands() const { return commands_; }

  std::u16string CssText() const override;

 private:
  ~CssShapeValue() override;

  // Two computed values are equal by their parts. Any other is equal to itself
  // alone, as Blink compares the commands of a CSS value by their addresses.
  bool EqualsSameType(const CssValue& other) const override;

  const WindRule wind_rule_;
  const scoped_refptr<const CssValuePair> origin_;
  const std::vector<CssShapeCommand> commands_;
  const Phase phase_;
};

// ray()
class CssRayValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) { return value.type() == Type::kRay; }

  CssRayValue(scoped_refptr<const CssPrimitiveValue> angle,
              CssValueId size,
              bool contain,
              CssPosition center);

  const CssPrimitiveValue& Angle() const { return *angle_; }
  CssValueId Size() const { return size_; }
  bool Contain() const { return contain_; }
  const CssPosition& Center() const { return center_; }

  std::u16string CssText() const override;

 private:
  ~CssRayValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssPrimitiveValue> angle_;
  const CssValueId size_;
  const bool contain_;
  const CssPosition center_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_SHAPE_VALUES_H_
