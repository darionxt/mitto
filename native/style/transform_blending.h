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
// How one list of transform functions goes over into another, and how two add
// up.
//
// Upstream: third_party/blink/renderer/platform/transforms/transform_operations.h

#ifndef MITTO_STYLE_TRANSFORM_BLENDING_H_
#define MITTO_STYLE_TRANSFORM_BLENDING_H_

#include "mitto/style/transform_operations.h"

namespace mitto {

// Whether a matrix between two lists may wait for the size of the box that both
// go by, for which CSS has no function.
enum class BoxDependentMatrix { kAllow, kDisallow };

// The list at `progress` of the way from `from` to `to`: function by function
// as long as both have the same ones, and what is left as one matrix. Where no
// matrix is between the two, or none that `box_dependent_matrix` allows, one
// list gives way to the other halfway.
// https://drafts.csswg.org/css-transforms-1/#interpolation-of-transforms
TransformOperations BlendTransforms(
    const TransformOperations& from,
    const TransformOperations& to,
    double progress,
    BoxDependentMatrix box_dependent_matrix = BoxDependentMatrix::kAllow);

// `addend` on top of `underlying` in the same way, or alone where the two do
// not add up.
// https://drafts.csswg.org/css-transforms-2/#combining-transform-lists
TransformOperations AccumulateTransforms(const TransformOperations& underlying,
                                         const TransformOperations& addend);

// Whether every matrix on the way from `from` to `to` can be told apart into
// the functions that make it up, so that none jumps halfway.
bool CanSmoothlyBlendTransforms(const TransformOperations& from,
                                const TransformOperations& to);

// The list for a style whose zoom is `factor` times as large.
TransformOperations ZoomTransforms(TransformOperations operations,
                                   double factor);

}  // namespace mitto

#endif  // MITTO_STYLE_TRANSFORM_BLENDING_H_
