// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The size and the ratio that the content of a replaced element has of itself.
//
// Upstream: third_party/blink/renderer/core/layout/natural_sizing_info.h
// Upstream: third_party/blink/renderer/core/layout/natural_sizing_info.cc

#ifndef MITTO_LAYOUT_NATURAL_SIZING_INFO_H_
#define MITTO_LAYOUT_NATURAL_SIZING_INFO_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

struct NaturalSizingInfo {
  static NaturalSizingInfo None() { return {{}, {}, false, false}; }
  // Of the size, with its ratio.
  static NaturalSizingInfo MakeFixed(const gfx::SizeF& natural_size) {
    return {natural_size, natural_size, true, true};
  }

  bool operator==(const NaturalSizingInfo&) const = default;

  gfx::SizeF size;
  // Empty for none.
  gfx::SizeF aspect_ratio;
  bool has_width = true;
  bool has_height = true;
};

struct PhysicalNaturalSizingInfo {
  static PhysicalNaturalSizingInfo None() { return {{}, {}, false, false}; }
  static PhysicalNaturalSizingInfo MakeFixed(const PhysicalSize& natural_size) {
    return {natural_size, natural_size, true, true};
  }
  static PhysicalNaturalSizingInfo FromSizingInfo(
      const NaturalSizingInfo& sizing_info) {
    return {PhysicalSize::FromSizeFRound(sizing_info.size),
            LayoutRatioFromSizeF(sizing_info.aspect_ratio),
            sizing_info.has_width, sizing_info.has_height};
  }

  bool operator==(const PhysicalNaturalSizingInfo&) const = default;

  PhysicalSize size;
  // Empty for none.
  PhysicalSize aspect_ratio;
  bool has_width = true;
  bool has_height = true;
};

// One side of an object of `ratio` by its other side.
float ResolveWidthForRatio(float height, const gfx::SizeF& ratio);
float ResolveHeightForRatio(float width, const gfx::SizeF& ratio);
LayoutUnit ResolveWidthForRatio(LayoutUnit height, const PhysicalSize& ratio);
LayoutUnit ResolveHeightForRatio(LayoutUnit width, const PhysicalSize& ratio);

// The size that an object of these takes in a box of the default size, by the
// default sizing algorithm with no size specified and a contain constraint:
// https://www.w3.org/TR/css3-images/#default-sizing
gfx::SizeF ConcreteObjectSize(const NaturalSizingInfo& sizing_info,
                              const gfx::SizeF& default_object_size);
PhysicalSize ConcreteObjectSize(const PhysicalNaturalSizingInfo& sizing_info,
                                const PhysicalSize& default_object_size);

}  // namespace mitto

#endif  // MITTO_LAYOUT_NATURAL_SIZING_INFO_H_
