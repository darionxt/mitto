// Copyright (C) 2011 Apple Inc. All rights reserved.
// Copyright (C) 2008 Apple Inc. All rights reserved.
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
// Copyright (C) 2006 Rob Buis <buis@kde.org>
// Copyright (C) 2008 Apple Inc. All right reserved.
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
// Copyright 2023 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2008 Apple Inc. All rights reserved.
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
// The values of images that are no plain url(), whose value is a CssUriValue,
// and of the few that hold an image: https://drafts.csswg.org/css-images/
//
// Upstream: third_party/blink/renderer/core/css/css_crossfade_value.h
// Upstream: third_party/blink/renderer/core/css/css_cursor_image_value.h
// Upstream: third_party/blink/renderer/core/css/css_gradient_value.h
// Upstream: third_party/blink/renderer/core/css/css_image_set_option_value.h
// Upstream: third_party/blink/renderer/core/css/css_image_set_type_value.h
// Upstream: third_party/blink/renderer/core/css/css_image_set_value.h
// Upstream: third_party/blink/renderer/core/css/css_paint_value.h
// Upstream: third_party/blink/renderer/core/css/css_reflect_value.h

#ifndef MITTO_CSS_CSS_IMAGE_VALUES_H_
#define MITTO_CSS_CSS_IMAGE_VALUES_H_

#include <optional>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/color.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_shape_values.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

// What every gradient has, but for -webkit-gradient().
class CssGradientValue : public CssValue {
 public:
  // A color, a hint between two ones without a color, or a color without a
  // place of its own.
  struct Stop {
    bool operator==(const Stop& other) const;

    scoped_refptr<const CssPrimitiveValue> offset;
    scoped_refptr<const CssValue> color;
  };

  // https://drafts.csswg.org/css-images-4/#color-interpolation-method
  struct Interpolation {
    friend bool operator==(const Interpolation&,
                           const Interpolation&) = default;

    Color::ColorSpace color_space = Color::ColorSpace::kOklab;
    Color::HueInterpolationMethod hue = Color::HueInterpolationMethod::kShorter;
  };

  // What a gradient's function says beside its shape.
  struct Common {
    Common();
    Common(const Common&);
    Common(Common&&);
    ~Common();

    friend bool operator==(const Common&, const Common&) = default;

    bool is_repeating = false;
    // Nullopt without an `in`.
    std::optional<Interpolation> interpolation;
    std::vector<Stop> stops;
  };

  static bool Is(const CssValue& value) {
    return value.type() >= Type::kLinearGradient &&
           value.type() <= Type::kConicGradient;
  }

  bool IsRepeating() const { return common_.is_repeating; }
  const std::optional<Interpolation>& interpolation() const {
    return common_.interpolation;
  }
  const std::vector<Stop>& Stops() const { return common_.stops; }

 protected:
  CssGradientValue(Type type, Common common);
  ~CssGradientValue() override;

  bool HasSameCommon(const CssGradientValue& other) const {
    return common_ == other.common_;
  }

  // Appends `in` and the color space, unless it is what the colors have
  // anyway, and the stops. `result` ends with a "(" or with what is before
  // them.
  void AppendInterpolation(std::u16string& result) const;
  void AppendStops(std::u16string& result) const;

 private:
  const Common common_;
};

// linear-gradient() and -webkit-linear-gradient()
class CssLinearGradientValue final : public CssGradientValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kLinearGradient;
  }

  // Where the gradient goes to, or where it starts if `is_prefixed`. All are
  // null without it, and no two of an angle and a side are set.
  struct Direction {
    scoped_refptr<const CssPrimitiveValue> angle;
    scoped_refptr<const CssIdentifierValue> side_x;
    scoped_refptr<const CssIdentifierValue> side_y;
  };

  CssLinearGradientValue(bool is_prefixed, Direction direction, Common common);

  bool IsPrefixed() const { return is_prefixed_; }
  const Direction& direction() const { return direction_; }

  std::u16string CssText() const override;

 private:
  ~CssLinearGradientValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const bool is_prefixed_;
  const Direction direction_;
};

// radial-gradient() and -webkit-radial-gradient()
class CssRadialGradientValue final : public CssGradientValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kRadialGradient;
  }

  // Each is null if it is not there.
  struct EndingShape {
    // circle or ellipse.
    scoped_refptr<const CssIdentifierValue> shape;
    // A keyword or one or two sizes.
    scoped_refptr<const CssIdentifierValue> size_keyword;
    scoped_refptr<const CssPrimitiveValue> size_x;
    scoped_refptr<const CssPrimitiveValue> size_y;
  };

  CssRadialGradientValue(bool is_prefixed,
                         EndingShape ending_shape,
                         CssPosition center,
                         Common common);

  bool IsPrefixed() const { return is_prefixed_; }
  const EndingShape& ending_shape() const { return ending_shape_; }
  const CssPosition& Center() const { return center_; }

  std::u16string CssText() const override;

 private:
  ~CssRadialGradientValue() override;

  std::u16string PrefixedCssText() const;

  bool EqualsSameType(const CssValue& other) const override;

  const bool is_prefixed_;
  const EndingShape ending_shape_;
  const CssPosition center_;
};

// conic-gradient()
class CssConicGradientValue final : public CssGradientValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kConicGradient;
  }

  // `from_angle` may be null.
  CssConicGradientValue(scoped_refptr<const CssPrimitiveValue> from_angle,
                        CssPosition center,
                        Common common);

  const CssPrimitiveValue* FromAngle() const { return from_angle_.get(); }
  const CssPosition& Center() const { return center_; }

  std::u16string CssText() const override;

 private:
  ~CssConicGradientValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssPrimitiveValue> from_angle_;
  const CssPosition center_;
};

// -webkit-gradient()
class CssDeprecatedGradientValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kDeprecatedGradient;
  }

  // One end of the gradient.
  struct End {
    bool operator==(const End& other) const;

    CssPosition point;
    // Null for a linear gradient.
    scoped_refptr<const CssPrimitiveValue> radius;
  };

  // Either both ends have a radius or neither has one. Each stop has an offset
  // and a color.
  CssDeprecatedGradientValue(End first,
                             End second,
                             std::vector<CssGradientValue::Stop> stops);

  const End& First() const { return first_; }
  const End& Second() const { return second_; }
  const std::vector<CssGradientValue::Stop>& Stops() const { return stops_; }

  std::u16string CssText() const override;

 private:
  ~CssDeprecatedGradientValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const End first_;
  const End second_;
  const std::vector<CssGradientValue::Stop> stops_;
};

// image() of a color.
class CssColorImageValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kColorImage;
  }

  explicit CssColorImageValue(scoped_refptr<const CssValue> color);

  const CssValue& color() const { return *color_; }

  std::u16string CssText() const override;

 private:
  ~CssColorImageValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> color_;
};

// -webkit-cross-fade(), and the cross-fade() of an image on its way to another,
// which the parser does not take.
class CssCrossfadeValue final : public CssValue {
 public:
  enum class Syntax {
    // With the share of the second image at the end.
    kPrefixed,
    // With the share of the first image next to it.
    kStandard,
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kCrossfade;
  }

  // Each image of a prefixed one may be `none`.
  CssCrossfadeValue(Syntax syntax,
                    scoped_refptr<const CssValue> from,
                    scoped_refptr<const CssValue> to,
                    scoped_refptr<const CssPrimitiveValue> percentage);

  Syntax syntax() const { return syntax_; }
  const CssValue& FromImage() const { return *from_; }
  const CssValue& ToImage() const { return *to_; }
  const CssPrimitiveValue& Percentage() const { return *percentage_; }

  std::u16string CssText() const override;

 private:
  ~CssCrossfadeValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const Syntax syntax_;
  const scoped_refptr<const CssValue> from_;
  const scoped_refptr<const CssValue> to_;
  const scoped_refptr<const CssPrimitiveValue> percentage_;
};

// paint()
class CssPaintValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) { return value.type() == Type::kPaint; }

  explicit CssPaintValue(scoped_refptr<const CssCustomIdentValue> name);

  const CssCustomIdentValue& Name() const { return *name_; }

  std::u16string CssText() const override;

 private:
  ~CssPaintValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssCustomIdentValue> name_;
};

// image-set()
class CssImageSetValue final : public CssValue {
 public:
  struct Option {
    bool operator==(const Option& other) const;

    std::u16string CssText() const;

    scoped_refptr<const CssValue> image;
    scoped_refptr<const CssPrimitiveValue> resolution;
    // The MIME type in type(), if it is there.
    std::optional<std::u16string> type;
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kImageSet;
  }

  explicit CssImageSetValue(std::vector<Option> options);

  const std::vector<Option>& Options() const { return options_; }

  std::u16string CssText() const override;

 private:
  ~CssImageSetValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const std::vector<Option> options_;
};

// An option of image-set() as a value of its own.
class CssImageSetOptionValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kImageSetOption;
  }

  explicit CssImageSetOptionValue(CssImageSetValue::Option option);

  std::u16string CssText() const override;

 private:
  ~CssImageSetOptionValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssImageSetValue::Option option_;
};

// An image of `cursor`, with the point of it that points.
class CssCursorImageValue final : public CssValue {
 public:
  struct HotSpot {
    friend bool operator==(const HotSpot&, const HotSpot&) = default;

    int x = 0;
    int y = 0;
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kCursorImage;
  }

  CssCursorImageValue(scoped_refptr<const CssValue> image,
                      std::optional<HotSpot> hot_spot);

  const CssValue& Image() const { return *image_; }
  const std::optional<HotSpot>& hot_spot() const { return hot_spot_; }

  std::u16string CssText() const override;

 private:
  ~CssCursorImageValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssValue> image_;
  const std::optional<HotSpot> hot_spot_;
};

// -webkit-box-reflect
class CssReflectValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kReflect;
  }

  // `mask`, which is as a border image, may be null.
  CssReflectValue(CssValueId direction,
                  scoped_refptr<const CssPrimitiveValue> offset,
                  scoped_refptr<const CssValue> mask);

  CssValueId Direction() const { return direction_; }
  const CssPrimitiveValue& Offset() const { return *offset_; }
  const CssValue* Mask() const { return mask_.get(); }

  std::u16string CssText() const override;

 private:
  ~CssReflectValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId direction_;
  const scoped_refptr<const CssPrimitiveValue> offset_;
  const scoped_refptr<const CssValue> mask_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_IMAGE_VALUES_H_
