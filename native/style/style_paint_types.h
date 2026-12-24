// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
//               2004, 2005 Rob Buis <buis@kde.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
//
// Based on khtml code by:
// Copyright (C) 2000-2003 Lars Knoll (knoll@kde.org)
//           (C) 2000-2003 Dirk Mueller (mueller@kde.org)
//           (C) 2002-2003 Apple Computer, Inc.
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
// Copyright (C) 2012 Adobe Systems Incorporated. All rights reserved.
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
// What a style has of SVG's paint, filters, reflections, cursors, shapes around
// which lines go, and the like.
//
// Upstream: cc/paint/paint_flags.h
// Upstream: third_party/blink/renderer/core/style/cursor_data.h
// Upstream: third_party/blink/renderer/core/style/filter_operation.h
// Upstream: third_party/blink/renderer/core/style/shape_value.h
// Upstream: third_party/blink/renderer/core/style/style_offset_rotation.h
// Upstream: third_party/blink/renderer/core/style/style_reflection.h
// Upstream: third_party/blink/renderer/core/style/svg_paint.h
// Upstream: third_party/blink/renderer/core/style/transform_origin.h

#ifndef MITTO_STYLE_STYLE_PAINT_TYPES_H_
#define MITTO_STYLE_STYLE_PAINT_TYPES_H_

#include <stdint.h>

#include <optional>
#include <variant>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_url_data.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/length.h"
#include "mitto/style/nine_piece_image.h"
#include "mitto/style/shadow_list.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_image.h"

namespace mitto {

// https://svgwg.org/svg2-draft/painting.html#SpecifyingPaint
struct SvgPaint {
  enum class Type : uint8_t {
    kNone,
    kColor,
    // With what is in place of it where the URL names no paint.
    kUrl,
    kUrlNone,
    kUrlColor,
    kContextFill,
    kContextStroke,
  };

  SvgPaint();
  explicit SvgPaint(const StyleColor& color);
  SvgPaint(const SvgPaint&);
  SvgPaint(SvgPaint&&);
  SvgPaint& operator=(const SvgPaint&);
  SvgPaint& operator=(SvgPaint&&);
  ~SvgPaint();

  static SvgPaint Black();

  bool operator==(const SvgPaint& other) const = default;

  Type type = Type::kNone;
  StyleColor color;
  std::optional<CssUrlData> url;
};

// https://drafts.csswg.org/filter-effects/#supported-filter-functions
struct FilterOperation {
  // A number, of which 1 is 100%, or the degrees of hue-rotate(); the radius of
  // blur(); the shadow of drop-shadow(); or a filter of SVG's.
  using Value = std::variant<double, Length, ShadowData, CssUrlData>;

  FilterOperation(CssValueId function, Value value);
  FilterOperation(const FilterOperation&);
  FilterOperation(FilterOperation&&);
  FilterOperation& operator=(const FilterOperation&);
  FilterOperation& operator=(FilterOperation&&);
  ~FilterOperation();

  bool operator==(const FilterOperation& other) const;

  // kInvalid for a filter of SVG's.
  CssValueId function;
  Value value;
  // What names a filter of SVG's, with how to fetch the document that has it,
  // which makes no two operations different. Null for any other.
  scoped_refptr<const CssUriValue> source;
};

using FilterOperations = std::vector<FilterOperation>;

// https://drafts.csswg.org/motion-1/#offset-rotate-property
struct StyleOffsetRotation {
  bool operator==(const StyleOffsetRotation& other) const = default;

  // In degrees, from the direction of the path if `is_auto`.
  float angle = 0;
  bool is_auto = true;
};

struct TransformOrigin {
  bool operator==(const TransformOrigin& other) const = default;

  Length x = Length::Percent(50);
  Length y = Length::Percent(50);
  float z = 0;
};

// How much of each limit a color takes. What is left has none.
// https://drafts.csswg.org/css-color-hdr/#dynamic-range-limit
struct DynamicRangeLimit {
  bool operator==(const DynamicRangeLimit& other) const = default;

  float standard_mix = 0;
  float constrained_mix = 0;
};

// What shape-outside gives but for none.
class ShapeValue : public base::RefCounted<ShapeValue> {
 public:
  // An image.
  explicit ShapeValue(scoped_refptr<const StyleImage> image);
  // A computed value that waits for nothing: a shape, a box or both, and the
  // same with the shape's lengths times the zoom.
  ShapeValue(scoped_refptr<const CssValue> shape,
             scoped_refptr<const CssValue> zoomed_shape);
  ShapeValue(const ShapeValue&) = delete;
  ShapeValue& operator=(const ShapeValue&) = delete;

  bool operator==(const ShapeValue& other) const;

  // Null for a shape.
  const StyleImage* GetImage() const { return image_.get(); }
  // Null for an image.
  const CssValue* Shape() const { return shape_.get(); }
  // Shape() with the lengths of its shape in layout's pixels, times the zoom,
  // as Blink's shapes keep them; a path() is as in Shape(), unzoomed. Null for
  // an image.
  const CssValue* ZoomedShape() const { return zoomed_shape_.get(); }

 private:
  friend class base::RefCounted<ShapeValue>;
  ~ShapeValue();

  const scoped_refptr<const StyleImage> image_;
  const scoped_refptr<const CssValue> shape_;
  const scoped_refptr<const CssValue> zoomed_shape_;
};

// -webkit-box-reflect
class StyleReflection : public base::RefCounted<StyleReflection> {
 public:
  StyleReflection(CssValueId direction, Length offset, NinePieceImage mask);
  StyleReflection(const StyleReflection&) = delete;
  StyleReflection& operator=(const StyleReflection&) = delete;

  bool operator==(const StyleReflection& other) const;

  CssValueId Direction() const { return direction_; }
  const Length& Offset() const { return offset_; }
  const NinePieceImage& Mask() const { return mask_; }

 private:
  friend class base::RefCounted<StyleReflection>;
  ~StyleReflection();

  const CssValueId direction_;
  const Length offset_;
  const NinePieceImage mask_;
};

// The images of cursor, from the first choice on.
class CursorList : public base::RefCounted<CursorList> {
 public:
  struct Cursor {
    Cursor(scoped_refptr<const StyleImage> image,
           std::optional<CssCursorImageValue::HotSpot> hot_spot);
    Cursor(const Cursor&);
    Cursor& operator=(const Cursor&);
    ~Cursor();

    bool operator==(const Cursor& other) const;

    scoped_refptr<const StyleImage> image;
    std::optional<CssCursorImageValue::HotSpot> hot_spot;
  };

  // `cursors` is not empty.
  explicit CursorList(std::vector<Cursor> cursors);
  CursorList(const CursorList&) = delete;
  CursorList& operator=(const CursorList&) = delete;

  bool operator==(const CursorList& other) const;

  const std::vector<Cursor>& Cursors() const { return cursors_; }

 private:
  friend class base::RefCounted<CursorList>;
  ~CursorList();

  const std::vector<Cursor> cursors_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_STYLE_PAINT_TYPES_H_
