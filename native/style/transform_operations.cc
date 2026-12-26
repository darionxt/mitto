// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/resolver/transform_builder.cc
// Upstream: third_party/blink/renderer/platform/transforms/interpolated_transform_operation.cc
// Upstream: third_party/blink/renderer/platform/transforms/rotate_transform_operation.cc

#include "mitto/style/transform_operations.h"

#include <stddef.h>

#include <algorithm>
#include <array>
#include <utility>

#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/length_functions.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"

namespace mitto {

namespace {

using Operation = TransformOperation;

// The arguments of one function.
class Arguments {
  STACK_ALLOCATED();

 public:
  Arguments(const CssFunctionValue& function,
            const CssToLengthConversionData& resolver)
      : function_(function), resolver_(resolver) {}

  size_t size() const { return function_.size(); }

  double Number(size_t index) const {
    return ComputeNumber(Item(index), resolver_);
  }
  double Degrees(size_t index) const {
    return ComputeDegrees(Item(index), resolver_);
  }
  double Pixels(size_t index) const {
    return ComputeLength<double>(Item(index), resolver_);
  }
  Length LengthOf(size_t index) const {
    return ConvertToLength(Item(index), resolver_);
  }

 private:
  const CssPrimitiveValue& Item(size_t index) const {
    return To<CssPrimitiveValue>(function_.Item(index));
  }

  const CssFunctionValue& function_;
  const CssToLengthConversionData& resolver_;
};

Operation::Parts CreateParts(const CssFunctionValue& function,
                             const CssToLengthConversionData& resolver) {
  const Arguments arguments(function, resolver);
  switch (function.FunctionType()) {
    case CssValueId::kScale: {
      const double x = arguments.Number(0);
      return Operation::Scale{
          .x = x, .y = arguments.size() > 1 ? arguments.Number(1) : x};
    }
    case CssValueId::kScaleX:
      return Operation::Scale{.x = arguments.Number(0)};
    case CssValueId::kScaleY:
      return Operation::Scale{.y = arguments.Number(0)};
    case CssValueId::kScaleZ:
      return Operation::Scale{.z = arguments.Number(0)};
    case CssValueId::kScale3d:
      return Operation::Scale{.x = arguments.Number(0),
                              .y = arguments.Number(1),
                              .z = arguments.Number(2)};
    case CssValueId::kTranslate:
      return Operation::Translate{
          .x = arguments.LengthOf(0),
          .y = arguments.size() > 1 ? arguments.LengthOf(1) : Length::Fixed(0)};
    case CssValueId::kTranslateX:
      return Operation::Translate{.x = arguments.LengthOf(0)};
    case CssValueId::kTranslateY:
      return Operation::Translate{.y = arguments.LengthOf(0)};
    case CssValueId::kTranslateZ:
      return Operation::Translate{.z = arguments.Pixels(0)};
    case CssValueId::kTranslate3d:
      return Operation::Translate{.x = arguments.LengthOf(0),
                                  .y = arguments.LengthOf(1),
                                  .z = arguments.Pixels(2)};
    case CssValueId::kRotateX:
      return Operation::Rotate{.axis = {1, 0, 0},
                               .angle = arguments.Degrees(0)};
    case CssValueId::kRotateY:
      return Operation::Rotate{.axis = {0, 1, 0},
                               .angle = arguments.Degrees(0)};
    case CssValueId::kRotate:
    case CssValueId::kRotateZ: {
      Operation::Rotate rotate{.angle = arguments.Degrees(0)};
      if (arguments.size() == 3) {
        rotate.origin = gfx::PointF(static_cast<float>(arguments.Pixels(1)),
                                    static_cast<float>(arguments.Pixels(2)));
      }
      return rotate;
    }
    case CssValueId::kRotate3d:
      return Operation::Rotate{
          .axis = {static_cast<float>(arguments.Number(0)),
                   static_cast<float>(arguments.Number(1)),
                   static_cast<float>(arguments.Number(2))},
          .angle = arguments.Degrees(3)};
    case CssValueId::kSkew:
      return Operation::Skew{
          .angle_x = arguments.Degrees(0),
          .angle_y = arguments.size() > 1 ? arguments.Degrees(1) : 0};
    case CssValueId::kSkewX:
      return Operation::Skew{.angle_x = arguments.Degrees(0)};
    case CssValueId::kSkewY:
      return Operation::Skew{.angle_y = arguments.Degrees(0)};
    case CssValueId::kMatrix:
      return Operation::Matrix{.matrix = gfx::Transform::Affine(
                                   arguments.Number(0), arguments.Number(1),
                                   arguments.Number(2), arguments.Number(3),
                                   resolver.zoom() * arguments.Number(4),
                                   resolver.zoom() * arguments.Number(5))};
    case CssValueId::kMatrix3d: {
      std::array<double, 16> values;
      for (size_t i = 0; i < values.size(); ++i) {
        values[i] = arguments.Number(i);
      }
      gfx::Transform matrix = gfx::Transform::ColMajor(values);
      matrix.Zoom(resolver.zoom());
      return Operation::Matrix{.matrix = matrix};
    }
    case CssValueId::kPerspective:
      return Operation::Perspective{
          .depth = CssIdentifierValue::Is(function.Item(0))
                       ? std::nullopt
                       : std::optional<double>(arguments.Pixels(0))};
    default:
      NOTREACHED();
  }
}

scoped_refptr<const CssValue> Number(double value) {
  return CssNumericLiteralValue::Create(value, CssUnit::kNumber);
}

scoped_refptr<const CssValue> Degrees(double value) {
  return CssNumericLiteralValue::Create(value, CssUnit::kDegrees);
}

scoped_refptr<const CssValue> Pixels(double value, float zoom) {
  return CssNumericLiteralValue::Create(value / zoom, CssUnit::kPixels);
}

CssValueList::Values ValuesOf(CssValueId function,
                              const Operation::Scale& scale) {
  switch (function) {
    case CssValueId::kScaleX:
      return {Number(scale.x)};
    case CssValueId::kScaleY:
      return {Number(scale.y)};
    case CssValueId::kScaleZ:
      return {Number(scale.z)};
    case CssValueId::kScale3d:
      return {Number(scale.x), Number(scale.y), Number(scale.z)};
    default:
      if (scale.x == scale.y) {
        return {Number(scale.x)};
      }
      return {Number(scale.x), Number(scale.y)};
  }
}

CssValueList::Values ValuesOf(CssValueId function,
                              const Operation::Translate& translate,
                              float zoom) {
  switch (function) {
    case CssValueId::kTranslateX:
      return {CssValueOfLength(translate.x, zoom)};
    case CssValueId::kTranslateY:
      return {CssValueOfLength(translate.y, zoom)};
    case CssValueId::kTranslateZ:
      return {Pixels(translate.z, zoom)};
    case CssValueId::kTranslate3d:
      return {CssValueOfLength(translate.x, zoom),
              CssValueOfLength(translate.y, zoom), Pixels(translate.z, zoom)};
    default:
      if (translate.y.IsZero()) {
        return {CssValueOfLength(translate.x, zoom)};
      }
      return {CssValueOfLength(translate.x, zoom),
              CssValueOfLength(translate.y, zoom)};
  }
}

CssValueList::Values ValuesOf(CssValueId function,
                              const Operation::Rotate& rotate) {
  if (function == CssValueId::kRotate3d) {
    return {Number(rotate.axis.x()), Number(rotate.axis.y()),
            Number(rotate.axis.z()), Degrees(rotate.angle)};
  }
  return {Degrees(rotate.angle)};
}

CssValueList::Values ValuesOf(CssValueId function,
                              const Operation::Skew& skew) {
  switch (function) {
    case CssValueId::kSkewX:
      return {Degrees(skew.angle_x)};
    case CssValueId::kSkewY:
      return {Degrees(skew.angle_y)};
    default:
      return {Degrees(skew.angle_x), Degrees(skew.angle_y)};
  }
}

}  // namespace

TransformOperation::Interpolated::Interpolated(
    std::vector<TransformOperation> from,
    std::vector<TransformOperation> to,
    double progress)
    : from(base::MakeRefCounted<SharedOperations>(std::move(from))),
      to(base::MakeRefCounted<SharedOperations>(std::move(to))),
      progress(progress) {}

TransformOperation::Interpolated::Interpolated(const Interpolated&) = default;
TransformOperation::Interpolated::Interpolated(Interpolated&&) = default;
TransformOperation::Interpolated& TransformOperation::Interpolated::operator=(
    const Interpolated&) = default;
TransformOperation::Interpolated& TransformOperation::Interpolated::operator=(
    Interpolated&&) = default;
TransformOperation::Interpolated::~Interpolated() = default;

bool TransformOperation::Interpolated::operator==(
    const Interpolated& other) const {
  const auto same_lists = [](const SharedOperations& a,
                             const SharedOperations& b) {
    return a.data == b.data;
  };
  return progress == other.progress &&
         base::ValuesEquivalent(from, other.from, same_lists) &&
         base::ValuesEquivalent(to, other.to, same_lists);
}

TransformOperation::TransformOperation(CssValueId function, Parts parts)
    : function(function), parts(std::move(parts)) {}

TransformOperation::TransformOperation(const TransformOperation&) = default;
TransformOperation::TransformOperation(TransformOperation&&) = default;
TransformOperation& TransformOperation::operator=(const TransformOperation&) =
    default;
TransformOperation& TransformOperation::operator=(TransformOperation&&) =
    default;
TransformOperation::~TransformOperation() = default;

void TransformOperation::Apply(const gfx::SizeF& box_size,
                               gfx::Transform& transform) const {
  std::visit(
      absl::Overload{
          [&](const Matrix& matrix) { transform.PreConcat(matrix.matrix); },
          [&](const Perspective& perspective) {
            if (perspective.depth) {
              transform.ApplyPerspectiveDepth(
                  std::max(1.0, *perspective.depth));
            }
          },
          [&](const Rotate& rotate) {
            const gfx::PointF origin = rotate.origin.value_or(gfx::PointF());
            transform.Translate(origin.x(), origin.y());
            if (function == CssValueId::kRotate) {
              transform.Rotate(rotate.angle);
            } else {
              transform.RotateAbout(rotate.axis, rotate.angle);
            }
            transform.Translate(-origin.x(), -origin.y());
          },
          [&](const Scale& scale) {
            transform.Scale3d(static_cast<float>(scale.x),
                              static_cast<float>(scale.y),
                              static_cast<float>(scale.z));
          },
          [&](const Skew& skew) { transform.Skew(skew.angle_x, skew.angle_y); },
          [&](const Translate& translate) {
            transform.Translate3d(
                FloatValueForLength(translate.x, box_size.width()),
                FloatValueForLength(translate.y, box_size.height()),
                static_cast<float>(translate.z));
          },
          [&](const Interpolated& interpolated) {
            const gfx::Transform from =
                TransformOf(interpolated.from->data, box_size);
            gfx::Transform blended =
                TransformOf(interpolated.to->data, box_size);
            if (!blended.Blend(from, interpolated.progress) &&
                interpolated.progress < 0.5) {
              blended = from;
            }
            transform.PreConcat(blended);
          },
      },
      parts);
}

bool TransformOperation::Is3dFunction() const {
  switch (function) {
    case CssValueId::kMatrix3d:
    case CssValueId::kPerspective:
    case CssValueId::kRotate3d:
    case CssValueId::kRotateX:
    case CssValueId::kRotateY:
    case CssValueId::kScale3d:
    case CssValueId::kScaleZ:
    case CssValueId::kTranslate3d:
    case CssValueId::kTranslateZ:
      return true;
    default:
      return std::holds_alternative<Interpolated>(parts);
  }
}

bool TransformOperation::DependsOnBoxSize() const {
  if (const auto* const translate = std::get_if<Translate>(&parts)) {
    return translate->x.HasPercent() || translate->y.HasPercent();
  }
  return std::holds_alternative<Interpolated>(parts);
}

scoped_refptr<const CssValue> TransformOperation::Value(
    float zoom,
    const gfx::SizeF& box_size) const {
  if (const auto* const matrix = std::get_if<Matrix>(&parts)) {
    return MatrixValue(matrix->matrix, zoom,
                       /*force_matrix3d=*/function == CssValueId::kMatrix3d);
  }
  const auto* const rotate = std::get_if<Rotate>(&parts);
  if ((rotate && rotate->origin) ||
      std::holds_alternative<Interpolated>(parts)) {
    gfx::Transform matrix;
    Apply(box_size, matrix);
    return MatrixValue(matrix, zoom);
  }
  CssValueList::Values values = std::visit(
      absl::Overload{
          [](const Matrix&) -> CssValueList::Values { NOTREACHED(); },
          [&](const Perspective& perspective) -> CssValueList::Values {
            if (!perspective.depth) {
              return {
                  base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNone)};
            }
            return {Pixels(*perspective.depth, zoom)};
          },
          [&](const Rotate& rotate) { return ValuesOf(function, rotate); },
          [&](const Scale& scale) { return ValuesOf(function, scale); },
          [&](const Skew& skew) { return ValuesOf(function, skew); },
          [&](const Translate& translate) {
            return ValuesOf(function, translate, zoom);
          },
          [](const Interpolated&) -> CssValueList::Values { NOTREACHED(); },
      },
      parts);
  return base::MakeRefCounted<CssFunctionValue>(
      function, CssValueList::Separator::kComma, std::move(values));
}

TransformOperations CreateTransformOperations(
    const CssValue& value,
    const CssToLengthConversionData& resolver) {
  TransformOperations operations;
  const auto add = [&](const CssFunctionValue& function) {
    operations.emplace_back(function.FunctionType(),
                            CreateParts(function, resolver));
  };
  if (const auto* const function = DynamicTo<CssFunctionValue>(&value)) {
    add(*function);
  } else if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& item : *list) {
      add(To<CssFunctionValue>(*item));
    }
  }
  return operations;
}

gfx::Transform TransformOf(base::span<const TransformOperation> operations,
                           const gfx::SizeF& box_size) {
  gfx::Transform transform;
  for (const TransformOperation& operation : operations) {
    operation.Apply(box_size, transform);
  }
  return transform;
}

scoped_refptr<const CssValue> MatrixValue(const gfx::Transform& matrix,
                                          float zoom,
                                          bool force_matrix3d) {
  const float scale = 1.0f / zoom;
  CssValueList::Values values;
  // Both have their values in column-major order.
  if (matrix.Is2dTransform() && !force_matrix3d) {
    values = {Number(matrix.rc(0, 0)),         Number(matrix.rc(1, 0)),
              Number(matrix.rc(0, 1)),         Number(matrix.rc(1, 1)),
              Number(matrix.rc(0, 3) * scale), Number(matrix.rc(1, 3) * scale)};
    return base::MakeRefCounted<CssFunctionValue>(
        CssValueId::kMatrix, CssValueList::Separator::kComma,
        std::move(values));
  }
  gfx::Transform unzoomed = matrix;
  unzoomed.Zoom(scale);
  for (int i = 0; i < 16; ++i) {
    values.push_back(Number(unzoomed.ColMajorData(i)));
  }
  return base::MakeRefCounted<CssFunctionValue>(CssValueId::kMatrix3d,
                                                CssValueList::Separator::kComma,
                                                std::move(values));
}

}  // namespace mitto
