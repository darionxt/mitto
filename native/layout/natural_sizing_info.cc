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
// Upstream: third_party/blink/renderer/core/layout/natural_sizing_info.cc

#include "mitto/layout/natural_sizing_info.h"

#include "mitto/geometry/layout_unit.h"

namespace mitto {

namespace {

float WidthOf(const gfx::SizeF& size) {
  return size.width();
}
float HeightOf(const gfx::SizeF& size) {
  return size.height();
}
LayoutUnit WidthOf(const PhysicalSize& size) {
  return size.width;
}
LayoutUnit HeightOf(const PhysicalSize& size) {
  return size.height;
}

template <typename SizingInfo, typename Size>
Size ConcreteObjectSizeImpl(const SizingInfo& sizing_info,
                            const Size& default_object_size) {
  if (sizing_info.has_width && sizing_info.has_height) {
    return sizing_info.size;
  }

  const Size& ratio = sizing_info.aspect_ratio;
  const auto default_width = WidthOf(default_object_size);
  const auto default_height = HeightOf(default_object_size);
  if (sizing_info.has_width) {
    const auto width = WidthOf(sizing_info.size);
    return Size(width, ratio.IsEmpty() ? default_height
                                       : ResolveHeightForRatio(width, ratio));
  }
  if (sizing_info.has_height) {
    const auto height = HeightOf(sizing_info.size);
    return Size(
        ratio.IsEmpty() ? default_width : ResolveWidthForRatio(height, ratio),
        height);
  }
  if (ratio.IsEmpty()) {
    return default_object_size;
  }
  // "A contain constraint is resolved by setting the concrete object size to
  //  the largest rectangle that has the object's intrinsic aspect ratio and
  //  additionally has neither width nor height larger than the constraint
  //  rectangle's width and height, respectively."
  const auto solution_width = ResolveWidthForRatio(default_height, ratio);
  if (solution_width <= default_width) {
    return Size(solution_width, default_height);
  }
  return Size(default_width, ResolveHeightForRatio(default_width, ratio));
}

}  // namespace

float ResolveWidthForRatio(float height, const gfx::SizeF& ratio) {
  return height * ratio.width() / ratio.height();
}

float ResolveHeightForRatio(float width, const gfx::SizeF& ratio) {
  return width * ratio.height() / ratio.width();
}

LayoutUnit ResolveWidthForRatio(LayoutUnit height, const PhysicalSize& ratio) {
  return height.MulDiv(ratio.width, ratio.height);
}

LayoutUnit ResolveHeightForRatio(LayoutUnit width, const PhysicalSize& ratio) {
  return width.MulDiv(ratio.height, ratio.width);
}

gfx::SizeF ConcreteObjectSize(const NaturalSizingInfo& sizing_info,
                              const gfx::SizeF& default_object_size) {
  return ConcreteObjectSizeImpl(sizing_info, default_object_size);
}

PhysicalSize ConcreteObjectSize(const PhysicalNaturalSizingInfo& sizing_info,
                                const PhysicalSize& default_object_size) {
  return ConcreteObjectSizeImpl(sizing_info, default_object_size);
}

}  // namespace mitto
