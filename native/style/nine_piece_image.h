// Copyright (c) 2013, Opera Software ASA. All rights reserved.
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
//     * Neither the name of Opera Software ASA nor the names of its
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
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2013 Apple Inc. All rights
// reserved.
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
// The image of a border or of a mask, which its sides cut into nine pieces:
// https://drafts.csswg.org/css-backgrounds/#border-images
//
// Upstream: third_party/blink/renderer/core/style/border_image_length.h
// Upstream: third_party/blink/renderer/core/style/nine_piece_image.h

#ifndef MITTO_STYLE_NINE_PIECE_IMAGE_H_
#define MITTO_STYLE_NINE_PIECE_IMAGE_H_

#include <stdint.h>

#include <variant>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value_id.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"
#include "mitto/style/style_image.h"

namespace mitto {

class CssValue;
class ComputedStyle;
class StyleResolverState;

class NinePieceImage {
 public:
  enum class Type : uint8_t { kBorder, kMask };
  // What a property sets but for the image, with Blink's names.
  enum class Part : uint8_t { kOutset, kRepeat, kSlice, kWidth };

  // A number of widths of the border, or a length.
  using Side = std::variant<double, Length>;

  struct Sides {
    bool operator==(const Sides& other) const = default;

    static Sides All(const Side& side) { return {side, side, side, side}; }

    Side top;
    Side right;
    Side bottom;
    Side left;
  };

  // How far `side` of an outset goes, beside a border of `border_width`.
  static LayoutUnit ComputeOutset(const Side& side, int border_width) {
    const double* const number = std::get_if<double>(&side);
    return number ? LayoutUnit(*number * border_width)
                  : LayoutUnit(std::get<Length>(side).Pixels());
  }

  // With the initial value of everything.
  explicit NinePieceImage(Type type);
  NinePieceImage(const NinePieceImage&);
  NinePieceImage(NinePieceImage&&);
  NinePieceImage& operator=(const NinePieceImage&);
  NinePieceImage& operator=(NinePieceImage&&);
  ~NinePieceImage();

  bool operator==(const NinePieceImage& other) const;

  // Null for none.
  const StyleImage* GetImage() const { return image_.get(); }
  // The widths of the border's sides, as border-image-width has them.
  const Sides& BorderSlices() const { return border_slices_; }
  const Sides& Outset() const { return outset_; }
  const LengthBox& ImageSlices() const { return image_slices_; }
  bool Fill() const { return fill_; }

  void SetImage(scoped_refptr<const StyleImage> image);
  // As they are, where SetValue() makes whole numbers of them.
  void SetImageSlices(LengthBox slices, bool fill);
  void SetInitial(Part part);
  void Inherit(Part part, const NinePieceImage& parent);
  void SetValue(Part part, StyleResolverState& state, const CssValue& value);

  // What -webkit-border-image and the mask of -webkit-box-reflect take: none,
  // or a list of an image and of the other parts.
  void SetWholeValue(StyleResolverState& state, const CssValue& value);

  scoped_refptr<const CssValue> PartValue(Part part,
                                          const ComputedStyle& style) const;
  scoped_refptr<const CssValue> WholeValue(const ComputedStyle& style) const;

 private:
  Type type_;
  bool fill_ = false;
  CssValueId horizontal_rule_ = CssValueId::kStretch;
  CssValueId vertical_rule_ = CssValueId::kStretch;
  scoped_refptr<const StyleImage> image_;
  // Percentages, and lengths that count the image's pixels.
  LengthBox image_slices_;
  Sides border_slices_;
  Sides outset_ = Sides::All(0.0);
};

}  // namespace mitto

#endif  // MITTO_STYLE_NINE_PIECE_IMAGE_H_
