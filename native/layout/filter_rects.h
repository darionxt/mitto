// Copyright (C) 2011 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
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
// Copyright (C) 2011 Apple Inc. All rights reserved.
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
// What the filters of a style draw of a rectangle: how far a blur or a shadow
// goes, where an offset moves it, and what part of its region a filter of SVG's
// fills. Blink builds the effects of a filter to paint them, and asks those.
// Here they are gone through once for each rectangle.
//
// Upstream: third_party/blink/renderer/core/style/filter_operations.h
// Upstream: third_party/blink/renderer/core/paint/filter_effect_builder.h

#ifndef MITTO_LAYOUT_FILTER_RECTS_H_
#define MITTO_LAYOUT_FILTER_RECTS_H_

#include <optional>

#include "mitto/style/style_paint_types.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

class LayoutObject;

// What a FilterEffectBuilder is made with.
struct FilterGeometry {
  // The box that the units of a <filter> are of, unzoomed.
  gfx::RectF reference_box;
  // What a percentage in a <filter> is of, unzoomed, if that is not the
  // viewport of the <filter> itself.
  std::optional<gfx::SizeF> viewport;
  // Of the lengths in a <filter>.
  float zoom = 1;
  // SetShorthandScale(): of those of a blur() and a drop-shadow().
  float shorthand_scale = 1;
};

// Blink works out twice how far filters go, and not to the same place.
enum class FilterBounds {
  // FilterOperations::MapRect(), for what a box draws.
  kPainted,
  // CompositorFilterOperations::MapRect(), for where in the page a rectangle in
  // the box shows. It gives whole pixels after each filter, and takes a
  // rectangle of those. Of a url(), Blink's goes less far than here for the
  // operators "erode" and "out", and as far each way for a displacement.
  kComposited,
};

// Of what FilterEffectBuilder::BuildFilterOperations() makes of `filters`, of
// the style of `object`. Nothing comes of a url() that refers to no <filter>,
// or to one without a primitive or a size of its own.
//
// Whether there is anything.
bool HasFilterEffect(const LayoutObject& object,
                     const FilterOperations& filters);
// Whether there is something of a url().
bool HasReferenceFilterEffect(const LayoutObject& object,
                              const FilterOperations& filters);
// CompositorFilterOperations::HasFilterThatMovesPixels().
bool HasFilterEffectThatMovesPixels(const LayoutObject& object,
                                    const FilterOperations& filters);

// LayoutObject::HasReflection(), of a box: nothing else has one.
bool HasReflection(const LayoutObject& object);

// What `filters`, of the style of `object`, make of `rect`.
gfx::RectF MapRectForFilters(const LayoutObject& object,
                             const FilterOperations& filters,
                             const FilterGeometry& geometry,
                             FilterBounds bounds,
                             const gfx::RectF& rect);

}  // namespace mitto

#endif  // MITTO_LAYOUT_FILTER_RECTS_H_
