// Copyright (C) 2003, 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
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
// A CSS color, as Blink's Color holds it: a color space, three parameters
// and an alpha, any of which may be missing (none). It gives its sRGB value
// as Blink's toSkColor4f() and Rgb() do, through the conversions of
// color_conversions.h, and writes an opaque color of a legacy color space as
// "#rrggbb", as SerializeAsCanvasColor() does. Named colors are
// color_data.cc's.
//
// The rest of Blink's Color, its conversion between other color spaces, its
// interpolation and color-mix() and its CSS serialization, comes with the
// style that first reads it (roadmap, M9).
//
// Upstream: third_party/blink/renderer/platform/graphics/color.cc

#ifndef MITTO_CSS_COLOR_H_
#define MITTO_CSS_COLOR_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <string_view>
#include <tuple>

namespace mitto {

// An RGBA quadruplet, as 0xAARRGGBB.
using RGBA32 = uint32_t;

struct NamedColor {
  const char* name;
  RGBA32 argb_value;
};

// The named color of `name`, in lower case, or null.
const NamedColor* FindColor(std::string_view name);

class Color {
 public:
  enum class ColorSpace : uint8_t {
    // All the following color spaces are represented by float values in
    // [0, 1], except where noted.
    kSRGB,
    kSRGBLinear,
    kDisplayP3,
    kDisplayP3Linear,
    kA98RGB,
    kProPhotoRGB,
    kRec2020,
    kRec2100Linear,
    kXYZD50,
    kXYZD65,
    kLab,
    kOklab,
    kLch,
    kOklch,
    // The legacy rgb() syntax, whose parameters are in [0, 255].
    kSRGBLegacy,
    kHSL,
    kHWB,
    kNone,
  };

  static bool IsLightnessFirstComponent(ColorSpace color_space) {
    return color_space == ColorSpace::kLab ||
           color_space == ColorSpace::kOklab ||
           color_space == ColorSpace::kLch || color_space == ColorSpace::kOklch;
  }
  static bool IsChromaSecondComponent(ColorSpace color_space) {
    return color_space == ColorSpace::kLch || color_space == ColorSpace::kOklch;
  }
  static bool IsLegacyColorSpace(ColorSpace color_space) {
    return color_space == ColorSpace::kSRGBLegacy ||
           color_space == ColorSpace::kHSL || color_space == ColorSpace::kHWB;
  }

  // Skia's SkColor4f, which toSkColor4f() gives: sRGB in [0, 1] and alpha.
  struct SkColor4f {
    float r;
    float g;
    float b;
    float a;

    // SkColor4f::toSkColor(): each channel rounded to 8 bits, as 0xAARRGGBB.
    RGBA32 ToSkColor() const;
  };

  constexpr Color() = default;
  Color(int r, int g, int b);
  Color(int r, int g, int b, int a);

  static constexpr Color FromRGB(int r, int g, int b) {
    return Color(0xFF000000 | ClampInt255(r) << 16 | ClampInt255(g) << 8 |
                 ClampInt255(b));
  }
  static constexpr Color FromRGBA(int r, int g, int b, int a) {
    return Color(ClampInt255(a) << 24 | ClampInt255(r) << 16 |
                 ClampInt255(g) << 8 | ClampInt255(b));
  }
  static constexpr Color FromRGBA32(RGBA32 color) { return Color(color); }

  // A color of `space` with these parameters, nullopt for none, as the
  // color functions make one. Alpha is clamped to [0, 1], a lightness to its
  // range and a chroma to 0 and up.
  static Color FromColorSpace(ColorSpace space,
                              std::optional<float> param0,
                              std::optional<float> param1,
                              std::optional<float> param2,
                              std::optional<float> alpha);
  static Color FromHSLA(std::optional<float> h,
                        std::optional<float> s,
                        std::optional<float> l,
                        std::optional<float> a);

  SkColor4f ToSkColor4f() const;

  // "#rrggbb" of an opaque color of a legacy color space, as Blink's
  // SerializeAsCanvasColor() writes it; that writes any other color as CSS,
  // which comes with M9's style.
  std::u16string SerializeAsCanvasColor() const;

  // The named color of `name`, in any case, or transparent and false.
  bool SetNamedColor(std::u16string_view name);

  bool IsOpaque() const { return Alpha() >= 1.0f; }

  float Param0() const { return param0_; }
  float Param1() const { return param1_; }
  float Param2() const { return param2_; }
  float Alpha() const { return alpha_; }
  void SetAlpha(float alpha) { alpha_ = alpha; }
  ColorSpace GetColorSpace() const { return color_space_; }

  int Red() const;
  int Green() const;
  int Blue() const;
  RGBA32 Rgb() const;

  Color MakeOpaque() const {
    Color opaque = *this;
    opaque.SetAlpha(1.0f);
    return opaque;
  }
  // The color that looks the same blended with white at an alpha of 60% to
  // 80%, as Blink's selection colors take it.
  Color BlendWithWhite() const;

  // A hex color's digits, without the hash: 3, 4, 6 or 8 of them.
  static bool ParseHexColor(std::u16string_view name, Color& color);

  static const Color kBlack;
  static const Color kTransparent;

 private:
  constexpr explicit Color(RGBA32 color)
      : param0_(((color >> 16) & 0xFF)),
        param1_(((color >> 8) & 0xFF)),
        param2_(((color >> 0) & 0xFF)),
        alpha_(((color >> 24) & 0xFF) / 255.f) {}

  static constexpr int ClampInt255(int x) {
    return x < 0 ? 0 : (x > 255 ? 255 : x);
  }

  std::tuple<float, float, float> ToSRGB() const;
  std::tuple<float, float, float> ToXYZD50() const;

  ColorSpace color_space_ = ColorSpace::kSRGBLegacy;
  bool param0_is_none_ = false;
  bool param1_is_none_ = false;
  bool param2_is_none_ = false;
  bool alpha_is_none_ = false;
  float param0_ = 0.0f;
  float param1_ = 0.0f;
  float param2_ = 0.0f;
  float alpha_ = 0.0f;
};

}  // namespace mitto

#endif  // MITTO_CSS_COLOR_H_
