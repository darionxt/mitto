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

#include "mitto/style/style_paint_types.h"

#include <utility>

#include "base/memory/values_equivalent.h"
#include "mitto/css/color.h"

namespace mitto {

SvgPaint::SvgPaint() = default;
SvgPaint::SvgPaint(const StyleColor& color)
    : type(Type::kColor), color(color) {}
SvgPaint::SvgPaint(const SvgPaint&) = default;
SvgPaint::SvgPaint(SvgPaint&&) = default;
SvgPaint& SvgPaint::operator=(const SvgPaint&) = default;
SvgPaint& SvgPaint::operator=(SvgPaint&&) = default;
SvgPaint::~SvgPaint() = default;

// static
SvgPaint SvgPaint::Black() {
  return SvgPaint(StyleColor(Color::kBlack));
}

FilterOperation::FilterOperation(CssValueId function, Value value)
    : function(function), value(std::move(value)) {}
FilterOperation::FilterOperation(const FilterOperation&) = default;
FilterOperation::FilterOperation(FilterOperation&&) = default;
FilterOperation& FilterOperation::operator=(const FilterOperation&) = default;
FilterOperation& FilterOperation::operator=(FilterOperation&&) = default;
FilterOperation::~FilterOperation() = default;

bool FilterOperation::operator==(const FilterOperation& other) const {
  return function == other.function && value == other.value;
}

ShapeValue::ShapeValue(scoped_refptr<const StyleImage> image)
    : image_(std::move(image)) {}

ShapeValue::ShapeValue(scoped_refptr<const CssValue> shape,
                       scoped_refptr<const CssValue> zoomed_shape)
    : shape_(std::move(shape)), zoomed_shape_(std::move(zoomed_shape)) {}

ShapeValue::~ShapeValue() = default;

bool ShapeValue::operator==(const ShapeValue& other) const {
  return base::ValuesEquivalent(image_, other.image_) &&
         base::ValuesEquivalent(shape_, other.shape_) &&
         base::ValuesEquivalent(zoomed_shape_, other.zoomed_shape_);
}

StyleReflection::StyleReflection(CssValueId direction,
                                 Length offset,
                                 NinePieceImage mask)
    : direction_(direction),
      offset_(std::move(offset)),
      mask_(std::move(mask)) {}

StyleReflection::~StyleReflection() = default;

bool StyleReflection::operator==(const StyleReflection& other) const {
  return direction_ == other.direction_ && offset_ == other.offset_ &&
         mask_ == other.mask_;
}

CursorList::Cursor::Cursor(scoped_refptr<const StyleImage> image,
                           std::optional<CssCursorImageValue::HotSpot> hot_spot)
    : image(std::move(image)), hot_spot(hot_spot) {}
CursorList::Cursor::Cursor(const Cursor&) = default;
CursorList::Cursor& CursorList::Cursor::operator=(const Cursor&) = default;
CursorList::Cursor::~Cursor() = default;

bool CursorList::Cursor::operator==(const Cursor& other) const {
  return base::ValuesEquivalent(image, other.image) &&
         hot_spot == other.hot_spot;
}

CursorList::CursorList(std::vector<Cursor> cursors)
    : cursors_(std::move(cursors)) {}

CursorList::~CursorList() = default;

bool CursorList::operator==(const CursorList& other) const {
  return cursors_ == other.cursors_;
}

}  // namespace mitto
