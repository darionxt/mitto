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
// Copyright (C) 2009 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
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
// Upstream: third_party/blink/renderer/platform/transforms/interpolated_transform_operation.cc
// Upstream: third_party/blink/renderer/platform/transforms/matrix_3d_transform_operation.cc
// Upstream: third_party/blink/renderer/platform/transforms/matrix_transform_operation.cc
// Upstream: third_party/blink/renderer/platform/transforms/perspective_transform_operation.cc
// Upstream: third_party/blink/renderer/platform/transforms/rotate_transform_operation.cc
// Upstream: third_party/blink/renderer/platform/transforms/scale_transform_operation.cc
// Upstream: third_party/blink/renderer/platform/transforms/skew_transform_operation.cc
// Upstream: third_party/blink/renderer/platform/transforms/transform_operations.cc
// Upstream: third_party/blink/renderer/platform/transforms/translate_transform_operation.cc

#include "mitto/style/transform_blending.h"

#include <stddef.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/blend.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/length.h"
#include "mitto/style/rotation.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/transform.h"

namespace mitto {

namespace {

using Operation = TransformOperation;

// TransformOperation::PrimitiveType(): the function that two have to be a form
// of to go over into each other.
// https://drafts.csswg.org/css-transforms-1/#interpolation-of-transform-functions
CssValueId PrimitiveOf(const Operation& operation) {
  if (std::holds_alternative<Operation::Scale>(operation.parts)) {
    return CssValueId::kScale3d;
  }
  if (std::holds_alternative<Operation::Translate>(operation.parts)) {
    return CssValueId::kTranslate3d;
  }
  if (const auto* const rotate =
          std::get_if<Operation::Rotate>(&operation.parts)) {
    // One around a point of its own stays apart from the others.
    return rotate->origin ? CssValueId::kRotate : CssValueId::kRotate3d;
  }
  return operation.function;
}

// The number of functions that go over into each other one by one, where the
// shorter list goes on with functions that do nothing.
size_t MatchingLength(const TransformOperations& a,
                      const TransformOperations& b) {
  const size_t shorter = std::min(a.size(), b.size());
  for (size_t i = 0; i < shorter; ++i) {
    if (PrimitiveOf(a[i]) != PrimitiveOf(b[i])) {
      return i;
    }
  }
  return std::max(a.size(), b.size());
}

// Null for one that does nothing.
const Operation* OperationAt(const TransformOperations& operations,
                             size_t index) {
  return index < operations.size() ? &operations[index] : nullptr;
}

// The form that two functions of one primitive go over into each other in.
CssValueId CommonFunctionOf(const Operation& a, const Operation& b) {
  if (a.function == b.function) {
    return a.function;
  }
  const CssValueId primitive = PrimitiveOf(a);
  if (primitive == CssValueId::kRotate3d || a.Is3dFunction() ||
      b.Is3dFunction()) {
    return primitive;
  }
  return primitive == CssValueId::kScale3d ? CssValueId::kScale
                                           : CssValueId::kTranslate;
}

Rotation RotationOf(const Operation::Rotate& rotate) {
  return {.axis = rotate.axis, .angle = rotate.angle};
}

double UsedDepth(double depth) {
  return std::max(1.0, depth);
}

double InverseDepthOf(const Operation::Perspective& perspective) {
  return perspective.depth ? 1 / UsedDepth(*perspective.depth) : 0;
}

Operation::Rotate BlendRotations(const Operation::Rotate* from,
                                 const Operation::Rotate* to,
                                 double progress) {
  // One that goes over into nothing keeps its axis, whatever that is.
  if (!from || !to) {
    Operation::Rotate rotate = from ? *from : *to;
    rotate.angle *= from ? 1 - progress : progress;
    return rotate;
  }
  if (to->origin) {
    return {.angle = Blend(from->angle, to->angle, progress),
            .origin = gfx::PointF(
                Blend(from->origin->x(), to->origin->x(), progress),
                Blend(from->origin->y(), to->origin->y(), progress))};
  }
  const Rotation rotation = Slerp(RotationOf(*from), RotationOf(*to), progress);
  return {.axis = rotation.axis, .angle = rotation.angle};
}

// `operation`'s parts, or those of a function that does nothing.
template <typename Parts>
Parts PartsOf(const Operation* operation) {
  return operation ? std::get<Parts>(operation->parts) : Parts();
}

// Of two functions of the same primitive, either of which may be null. There is
// none between two matrices of which one cannot be taken apart.
std::optional<Operation> BlendOperations(const Operation* from,
                                         const Operation* to,
                                         double progress) {
  const Operation& either = to ? *to : *from;
  const CssValueId function =
      from && to ? CommonFunctionOf(*from, *to) : either.function;
  return std::visit(
      absl::Overload{
          [&](const Operation::Matrix&) -> std::optional<Operation> {
            Operation::Matrix matrix = PartsOf<Operation::Matrix>(to);
            if (!matrix.matrix.Blend(PartsOf<Operation::Matrix>(from).matrix,
                                     progress)) {
              return std::nullopt;
            }
            return Operation(matrix.matrix.Is2dTransform()
                                 ? function
                                 : CssValueId::kMatrix3d,
                             matrix);
          },
          [&](const Operation::Perspective&) -> std::optional<Operation> {
            const double inverse = Blend(
                InverseDepthOf(PartsOf<Operation::Perspective>(from)),
                InverseDepthOf(PartsOf<Operation::Perspective>(to)), progress);
            Operation::Perspective perspective;
            if (inverse > 0 && std::isnormal(inverse)) {
              perspective.depth = 1 / inverse;
            }
            return Operation(function, perspective);
          },
          [&](const Operation::Rotate&) -> std::optional<Operation> {
            return Operation(
                function,
                BlendRotations(
                    from ? &std::get<Operation::Rotate>(from->parts) : nullptr,
                    to ? &std::get<Operation::Rotate>(to->parts) : nullptr,
                    progress));
          },
          [&](const Operation::Scale&) -> std::optional<Operation> {
            const auto start = PartsOf<Operation::Scale>(from);
            const auto end = PartsOf<Operation::Scale>(to);
            return Operation(
                function,
                Operation::Scale{.x = Blend(start.x, end.x, progress),
                                 .y = Blend(start.y, end.y, progress),
                                 .z = Blend(start.z, end.z, progress)});
          },
          [&](const Operation::Skew&) -> std::optional<Operation> {
            const auto start = PartsOf<Operation::Skew>(from);
            const auto end = PartsOf<Operation::Skew>(to);
            return Operation(
                function,
                Operation::Skew{
                    .angle_x = Blend(start.angle_x, end.angle_x, progress),
                    .angle_y = Blend(start.angle_y, end.angle_y, progress)});
          },
          [&](const Operation::Translate&) -> std::optional<Operation> {
            const auto start = PartsOf<Operation::Translate>(from);
            const auto end = PartsOf<Operation::Translate>(to);
            constexpr auto kAll = Length::ValueRange::kAll;
            return Operation(
                function,
                Operation::Translate{.x = end.x.Blend(start.x, progress, kAll),
                                     .y = end.y.Blend(start.y, progress, kAll),
                                     .z = Blend(start.z, end.z, progress)});
          },
          [&](const Operation::Interpolated&) -> std::optional<Operation> {
            const auto list_of = [](const Operation* operation) {
              return operation ? TransformOperations{*operation}
                               : TransformOperations();
            };
            return Operation(
                CssValueId::kInvalid,
                Operation::Interpolated(list_of(from), list_of(to), progress));
          },
      },
      either.parts);
}

bool IsSingularMatrix(const Operation& operation) {
  const auto* const matrix = std::get_if<Operation::Matrix>(&operation.parts);
  return matrix && !matrix->matrix.IsInvertible();
}

Operation ZoomOperation(Operation operation, double factor) {
  std::visit(
      absl::Overload{
          [factor](Operation::Matrix& matrix) { matrix.matrix.Zoom(factor); },
          [factor](Operation::Perspective& perspective) {
            if (perspective.depth) {
              *perspective.depth *= factor;
            }
          },
          [factor](Operation::Rotate& rotate) {
            if (rotate.origin) {
              rotate.origin->Scale(factor);
            }
          },
          [](Operation::Scale&) {}, [](Operation::Skew&) {},
          [factor](Operation::Translate& translate) {
            translate.x = translate.x.Zoom(factor);
            translate.y = translate.y.Zoom(factor);
            translate.z *= factor;
          },
          [factor](Operation::Interpolated& interpolated) {
            interpolated = Operation::Interpolated(
                ZoomTransforms(interpolated.from->data, factor),
                ZoomTransforms(interpolated.to->data, factor),
                interpolated.progress);
          }},
      operation.parts);
  return operation;
}

std::optional<Operation> BlendAsMatrices(
    base::span<const Operation> from,
    base::span<const Operation> to,
    double progress,
    BoxDependentMatrix box_dependent_matrix) {
  if (std::ranges::any_of(from, &Operation::DependsOnBoxSize) ||
      std::ranges::any_of(to, &Operation::DependsOnBoxSize)) {
    if (box_dependent_matrix == BoxDependentMatrix::kDisallow) {
      return std::nullopt;
    }
    return Operation(CssValueId::kInvalid,
                     Operation::Interpolated(
                         TransformOperations(from.begin(), from.end()),
                         TransformOperations(to.begin(), to.end()), progress));
  }
  const gfx::Transform start = TransformOf(from, gfx::SizeF());
  gfx::Transform matrix = TransformOf(to, gfx::SizeF());
  if (!start.IsInvertible() || !matrix.IsInvertible()) {
    return std::nullopt;
  }
  if (!matrix.Blend(start, progress) && progress < 0.5) {
    matrix = start;
  }
  return Operation(CssValueId::kMatrix3d, Operation::Matrix{.matrix = matrix});
}

CssValueId FunctionOf(const Rotation& rotation) {
  const bool has_x = rotation.axis.x() != 0;
  const bool has_y = rotation.axis.y() != 0;
  const bool has_z = rotation.axis.z() != 0;
  if (has_x && !has_y && !has_z) {
    return CssValueId::kRotateX;
  }
  if (has_y && !has_x && !has_z) {
    return CssValueId::kRotateY;
  }
  if (has_z && !has_x && !has_y) {
    return CssValueId::kRotateZ;
  }
  return CssValueId::kRotate3d;
}

CssValueId FunctionOf(const Operation::Scale& scale) {
  if (scale.z != 1) {
    return scale.x == 1 && scale.y == 1 ? CssValueId::kScaleZ
                                        : CssValueId::kScale3d;
  }
  if (scale.y == 1) {
    return CssValueId::kScaleX;
  }
  return scale.x == 1 ? CssValueId::kScaleY : CssValueId::kScale;
}

CssValueId FunctionOf(const Operation::Translate& translate) {
  const bool has_x = !translate.x.IsZero();
  const bool has_y = !translate.y.IsZero();
  if (translate.z != 0) {
    return has_x || has_y ? CssValueId::kTranslate3d : CssValueId::kTranslateZ;
  }
  if (!has_y) {
    return CssValueId::kTranslateX;
  }
  return has_x ? CssValueId::kTranslate : CssValueId::kTranslateY;
}

Length AddLengths(const Length& a, const Length& b) {
  // Blink takes an expression, such as min(10px, 5%), for nothing.
  const auto parts_of = [](const Length& length) {
    return length.IsCalculated() && length.GetCalculationValue().IsExpression()
               ? PixelsAndPercent()
               : length.GetPixelsAndPercent();
  };
  PixelsAndPercent sum = parts_of(a);
  sum += parts_of(b);
  if (sum.percent == 0) {
    return Length::Fixed(sum.pixels);
  }
  if (sum.pixels == 0) {
    return Length::Percent(sum.percent);
  }
  return Length(
      base::MakeRefCounted<CalculationValue>(sum, Length::ValueRange::kAll));
}

// Of two functions of the same primitive, or none for two matrices of which one
// cannot be taken apart.
std::optional<Operation> AccumulateOperations(const Operation& underlying,
                                              const Operation& addend) {
  return std::visit(
      absl::Overload{
          [&](Operation::Matrix matrix) -> std::optional<Operation> {
            if (!matrix.matrix.Accumulate(
                    std::get<Operation::Matrix>(addend.parts).matrix)) {
              return std::nullopt;
            }
            return Operation(underlying.function, matrix);
          },
          [&](Operation::Perspective perspective) -> std::optional<Operation> {
            const auto& other = std::get<Operation::Perspective>(addend.parts);
            if (!perspective.depth) {
              perspective = other;
            } else if (other.depth) {
              const double a = UsedDepth(*perspective.depth);
              const double b = UsedDepth(*other.depth);
              perspective.depth = (a * b) / (a + b);
            }
            return Operation(underlying.function, perspective);
          },
          [&](const Operation::Rotate& rotate) -> std::optional<Operation> {
            const auto& other = std::get<Operation::Rotate>(addend.parts);
            // Only an attribute gives a rotation a point of its own, and so no
            // keyframe does.
            DCHECK(!other.origin);
            const Rotation sum =
                AddRotations(RotationOf(rotate), RotationOf(other));
            return Operation(
                FunctionOf(sum),
                Operation::Rotate{.axis = sum.axis, .angle = sum.angle});
          },
          [&](Operation::Scale scale) -> std::optional<Operation> {
            const auto& other = std::get<Operation::Scale>(addend.parts);
            scale.x += other.x - 1;
            scale.y += other.y - 1;
            scale.z += other.z - 1;
            return Operation(FunctionOf(scale), scale);
          },
          [&](Operation::Skew skew) -> std::optional<Operation> {
            const auto& other = std::get<Operation::Skew>(addend.parts);
            skew.angle_x += other.angle_x;
            skew.angle_y += other.angle_y;
            return Operation(underlying.function, skew);
          },
          [&](Operation::Translate translate) -> std::optional<Operation> {
            const auto& other = std::get<Operation::Translate>(addend.parts);
            translate.x = AddLengths(translate.x, other.x);
            translate.y = AddLengths(translate.y, other.y);
            translate.z += other.z;
            return Operation(FunctionOf(translate), translate);
          },
          // Only `inherit` gives a keyframe one, which Blink doesn't expect
          // either.
          [](const Operation::Interpolated&) -> std::optional<Operation> {
            NOTREACHED();
          },
      },
      underlying.parts);
}

}  // namespace

TransformOperations BlendTransforms(const TransformOperations& from,
                                    const TransformOperations& to,
                                    double progress,
                                    BoxDependentMatrix box_dependent_matrix) {
  if (from == to) {
    return to;
  }
  const TransformOperations& nearer = progress < 0.5 ? from : to;
  const size_t matching_length = MatchingLength(from, to);
  TransformOperations result;
  for (size_t i = 0; i < matching_length; ++i) {
    std::optional<Operation> blended =
        BlendOperations(OperationAt(from, i), OperationAt(to, i), progress);
    if (!blended) {
      return nearer;
    }
    result.push_back(*std::move(blended));
  }
  if (matching_length < std::max(from.size(), to.size())) {
    std::optional<Operation> blended =
        BlendAsMatrices(base::span(from).subspan(matching_length),
                        base::span(to).subspan(matching_length), progress,
                        box_dependent_matrix);
    if (!blended) {
      return nearer;
    }
    result.push_back(*std::move(blended));
  }
  return result;
}

TransformOperations AccumulateTransforms(const TransformOperations& underlying,
                                         const TransformOperations& addend) {
  const size_t matching_length = MatchingLength(underlying, addend);
  TransformOperations result;
  for (size_t i = 0; i < matching_length; ++i) {
    const Operation* const first = OperationAt(underlying, i);
    const Operation* const second = OperationAt(addend, i);
    if (!first || !second) {
      result.push_back(first ? *first : *second);
      continue;
    }
    std::optional<Operation> sum = AccumulateOperations(*first, *second);
    if (!sum) {
      return addend;
    }
    result.push_back(*std::move(sum));
  }
  if (matching_length < std::max(underlying.size(), addend.size())) {
    gfx::Transform matrix = TransformOf(
        base::span(underlying).subspan(matching_length), gfx::SizeF());
    if (!matrix.Accumulate(TransformOf(
            base::span(addend).subspan(matching_length), gfx::SizeF()))) {
      return addend;
    }
    result.emplace_back(CssValueId::kMatrix3d,
                        Operation::Matrix{.matrix = matrix});
  }
  return result;
}

bool CanSmoothlyBlendTransforms(const TransformOperations& from,
                                const TransformOperations& to) {
  if (std::ranges::any_of(from, &IsSingularMatrix) ||
      std::ranges::any_of(to, &IsSingularMatrix)) {
    return false;
  }
  const size_t matching_length = MatchingLength(from, to);
  return std::ranges::all_of(
      std::array{&from, &to},
      [matching_length](const TransformOperations* operations) {
        return matching_length >= operations->size() ||
               TransformOf(base::span(*operations).subspan(matching_length),
                           gfx::SizeF())
                   .IsInvertible();
      });
}

TransformOperations ZoomTransforms(TransformOperations operations,
                                   double factor) {
  for (Operation& operation : operations) {
    operation = ZoomOperation(std::move(operation), factor);
  }
  return operations;
}

}  // namespace mitto
