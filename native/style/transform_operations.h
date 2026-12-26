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
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// The functions that transform, translate, rotate and scale give a box:
// https://drafts.csswg.org/css-transforms-2/#transform-functions
//
// Upstream: third_party/blink/renderer/platform/transforms/interpolated_transform_operation.h
// Upstream: third_party/blink/renderer/platform/transforms/matrix_3d_transform_operation.h
// Upstream: third_party/blink/renderer/platform/transforms/matrix_transform_operation.h
// Upstream: third_party/blink/renderer/platform/transforms/perspective_transform_operation.h
// Upstream: third_party/blink/renderer/platform/transforms/rotate_transform_operation.h
// Upstream: third_party/blink/renderer/platform/transforms/scale_transform_operation.h
// Upstream: third_party/blink/renderer/platform/transforms/skew_transform_operation.h
// Upstream: third_party/blink/renderer/platform/transforms/transform_operations.h
// Upstream: third_party/blink/renderer/platform/transforms/translate_transform_operation.h

#ifndef MITTO_STYLE_TRANSFORM_OPERATIONS_H_
#define MITTO_STYLE_TRANSFORM_OPERATIONS_H_

#include <optional>
#include <variant>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/length.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/geometry/vector3d_f.h"

namespace mitto {

class CssValue;
class CssToLengthConversionData;

// Lengths are in pixels with the zoom in them, and angles in degrees.
struct TransformOperation {
  struct Matrix {
    bool operator==(const Matrix& other) const = default;

    gfx::Transform matrix;
  };

  struct Perspective {
    bool operator==(const Perspective& other) const = default;

    // nullopt for none.
    std::optional<double> depth;
  };

  struct Rotate {
    bool operator==(const Rotate& other) const = default;

    gfx::Vector3dF axis = {0, 0, 1};
    double angle = 0;
    // The point that a rotate() of SVG's transform attribute turns around.
    std::optional<gfx::PointF> origin;
  };

  struct Scale {
    bool operator==(const Scale& other) const = default;

    double x = 1;
    double y = 1;
    double z = 1;
  };

  struct Skew {
    bool operator==(const Skew& other) const = default;

    double angle_x = 0;
    double angle_y = 0;
  };

  struct Translate {
    bool operator==(const Translate& other) const = default;

    Length x = Length::Fixed(0);
    Length y = Length::Fixed(0);
    double z = 0;
  };

  // The matrices of two lists as they go over into each other, one of which
  // takes the size of the box. CSS has no function for it. Its copies share the
  // lists: each additive animation on top puts one into both of its own, which
  // would double them every time.
  struct Interpolated {
    using SharedOperations =
        base::RefCountedData<std::vector<TransformOperation>>;

    Interpolated(std::vector<TransformOperation> from,
                 std::vector<TransformOperation> to,
                 double progress);
    Interpolated(const Interpolated&);
    Interpolated(Interpolated&&);
    Interpolated& operator=(const Interpolated&);
    Interpolated& operator=(Interpolated&&);
    ~Interpolated();

    bool operator==(const Interpolated& other) const;

    scoped_refptr<const SharedOperations> from;
    scoped_refptr<const SharedOperations> to;
    double progress;
  };

  using Parts = std::variant<Matrix,
                             Perspective,
                             Rotate,
                             Scale,
                             Skew,
                             Translate,
                             Interpolated>;

  TransformOperation(CssValueId function, Parts parts);
  TransformOperation(const TransformOperation&);
  TransformOperation(TransformOperation&&);
  TransformOperation& operator=(const TransformOperation&);
  TransformOperation& operator=(TransformOperation&&);
  ~TransformOperation();

  bool operator==(const TransformOperation& other) const = default;

  // Transforms a box of `box_size` by this before `transform`.
  void Apply(const gfx::SizeF& box_size, gfx::Transform& transform) const;

  // Whether the function is one in space, even if its values keep to the
  // plane.
  bool Is3dFunction() const;
  // Whether it transforms boxes of different sizes in different ways, as a
  // translation by a percentage does.
  bool DependsOnBoxSize() const;

  // The function with its values, where lengths are for a style of `zoom`, or
  // the matrix that a box of `box_size` gets where CSS has no function.
  scoped_refptr<const CssValue> Value(float zoom,
                                      const gfx::SizeF& box_size) const;

  // As its name in CSS, such as kTranslateX. translate, rotate and scale have
  // kTranslate3d, kRotate3d and kScale3d, and an interpolated one kInvalid.
  CssValueId function;
  Parts parts;
};

using TransformOperations = std::vector<TransformOperation>;
// What translate, rotate and scale give, which a style holds only if it has it.
using SharedTransformOperation = base::RefCountedData<TransformOperation>;

// Of a list of functions, of one, or of none.
TransformOperations CreateTransformOperations(
    const CssValue& value,
    const CssToLengthConversionData& resolver);

gfx::Transform TransformOf(base::span<const TransformOperation> operations,
                           const gfx::SizeF& box_size);

// matrix(), or matrix3d() for one that is not in the plane, for a style of
// `zoom`.
scoped_refptr<const CssValue> MatrixValue(const gfx::Transform& matrix,
                                          float zoom,
                                          bool force_matrix3d = false);

}  // namespace mitto

#endif  // MITTO_STYLE_TRANSFORM_OPERATIONS_H_
