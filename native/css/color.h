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
// color_conversions.h, converts itself to another color space, mixes with
// another color as color-mix() does, and writes itself as CSS and as a canvas
// does. Named colors are color_data.cc's.
//
// Upstream: third_party/blink/renderer/platform/graphics/color.cc
// Upstream: third_party/blink/renderer/platform/graphics/color.h

#ifndef MITTO_CSS_COLOR_H_
#define MITTO_CSS_COLOR_H_

#include <stdint.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>

#include "mitto/bindings/runtime_feature_set.h"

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

  // https://www.w3.org/TR/css-color-4/#hue-interpolation
  enum class HueInterpolationMethod : uint8_t {
    kShorter,
    kLonger,
    kIncreasing,
    kDecreasing,
  };

  // Whether color() names the space.
  static bool IsPredefinedColorSpace(ColorSpace color_space);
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
  // Whether a hue is one of the parameters.
  static bool ColorSpaceHasHue(ColorSpace color_space) {
    return color_space == ColorSpace::kHSL || color_space == ColorSpace::kHWB ||
           IsChromaSecondComponent(color_space);
  }

  // The space as CSS names it, or the function that makes a color of it.
  static std::string_view ColorSpaceToString(ColorSpace color_space);
  // What follows "in" in color-mix(): "oklch longer hue".
  static std::string SerializeInterpolationSpace(
      ColorSpace color_space,
      HueInterpolationMethod hue_interpolation_method);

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

  // https://drafts.csswg.org/css-color-4/#interpolation: the color at
  // `percentage`, from 0 to 1, of the way from `color1` to `color2`.
  // `hue_method` is the shorter one where it is nullopt.
  static Color InterpolateColors(
      ColorSpace interpolation_space,
      std::optional<HueInterpolationMethod> hue_method,
      Color color1,
      Color color2,
      float percentage);
  // The same with the alpha multiplied.
  static Color FromColorMix(ColorSpace interpolation_space,
                            std::optional<HueInterpolationMethod> hue_method,
                            Color color1,
                            Color color2,
                            float percentage,
                            float alpha_multiplier);

  // Converts the color, whose missing components count as 0 unless
  // `resolve_missing_components` is false. A hue that the color has no chroma
  // for comes out missing.
  void ConvertToColorSpace(ColorSpace destination_color_space,
                           bool resolve_missing_components = true);
  // The same, but components that are missing stay so where the new space has
  // analogous ones.
  // https://drafts.csswg.org/css-color-4/#interpolation-missing
  void ConvertToColorSpaceForInterpolation(ColorSpace destination_color_space);
  // Gives a computed value's numbers for the NaN and the infinities that a
  // parsed color keeps.
  void ResolveNonFiniteValues();

  SkColor4f ToSkColor4f() const;

  // "#rrggbb" of an opaque color of a legacy color space, and any other color
  // as CSS.
  std::u16string SerializeAsCanvasColor() const;
  // https://drafts.csswg.org/css-color/#serializing-color-values
  std::u16string SerializeAsCssColor() const;

  // The named color of `name`, in any case, or transparent and false.
  bool SetNamedColor(std::u16string_view name);

  bool operator==(const Color& other) const = default;

  bool IsOpaque() const { return Alpha() >= 1.0f; }
  bool IsLegacy() const {
    return IsLegacyColorSpace(color_space_) && !HasNoneParams();
  }
  bool HasNoneParams() const {
    return param0_is_none_ || param1_is_none_ || param2_is_none_ ||
           alpha_is_none_;
  }

  bool Param0IsNone() const { return param0_is_none_; }
  bool Param1IsNone() const { return param1_is_none_; }
  bool Param2IsNone() const { return param2_is_none_; }
  bool AlphaIsNone() const { return alpha_is_none_; }

  float Param0() const { return param0_; }
  float Param1() const { return param1_; }
  float Param2() const { return param2_; }
  float Alpha() const { return alpha_; }
  void SetAlpha(float alpha) { alpha_ = alpha; }
  ColorSpace GetColorSpace() const { return color_space_; }
  // The space in which the color goes over into another one of its kind.
  // https://drafts.csswg.org/css-color-4/#interpolation-space
  ColorSpace GetColorInterpolationSpace() const {
    return IsLegacy() ? ColorSpace::kSRGBLegacy : ColorSpace::kOklab;
  }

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

  // A hex color's digits, without the hash: 3 or 6 of them, or 4 or 8 with
  // an alpha.
  static bool ParseHexColor(std::u16string_view name,
                            const bindings::RuntimeFeatureSet& features,
                            Color& color);

  static const Color kBlack;
  static const Color kWhite;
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

  static float HueInterpolation(float value1,
                                float value2,
                                float percentage,
                                HueInterpolationMethod hue_method);
  // Gives a component that one of the two colors is missing the other's value.
  static void SubstituteMissingParameters(Color& color1, Color& color2);

  // The components of `interpolation_space` that are to be missing because
  // this color's analogous ones are.
  std::array<bool, 3> GetAnalogousMissingComponents(
      ColorSpace interpolation_space) const;
  void CarryForwardAnalogousMissingComponents(
      const std::array<bool, 3>& missing_components);
  void ResolveMissingComponents();
  // Multiplies the components by the alpha, which it returns and makes 1.
  float PremultiplyColor();
  void UnpremultiplyColor();

  std::tuple<float, float, float> ToSRGB() const;
  std::tuple<float, float, float> ToXYZD50() const;

  std::string SerializeLegacyColorAsCssColor() const;
  std::string SerializeModernHslAndHwb() const;
  std::string SerializeInternal() const;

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
