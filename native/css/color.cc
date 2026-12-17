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
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/graphics/color.cc
// Upstream: third_party/blink/renderer/platform/geometry/blend.h

#include "mitto/css/color.h"

#include <math.h>

#include <algorithm>
#include <array>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/color_conversions.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

const Color Color::kBlack = Color(0xFF000000);
const Color Color::kWhite = Color(0xFFFFFFFF);
const Color Color::kTransparent = Color(0x00000000);

namespace {

const int kCStartAlpha = 153;     // 60%
const int kCEndAlpha = 204;       // 80%;
const int kCAlphaIncrement = 17;  // Increments in between.

// The chroma of lch and oklch under which a color counts as achromatic.
constexpr float kAchromaticChromaThreshold = 0.02;

float AngleToUnitCircleDegrees(float angle) {
  return fmod(fmod(angle, 360.f) + 360.f, 360.f);
}

float Blend(float from, float to, double progress) {
  return static_cast<float>(from + (to - from) * progress);
}

// `value`, or what stands for it in a computed value if it is not finite.
float ResolveNonFiniteChannel(float value,
                              float negative_infinity_substitution,
                              float positive_infinity_substitution) {
  if (isfinite(value)) {
    return value;
  }
  if (isnan(value)) {
    return 0.0f;
  }
  return value < 0 ? negative_infinity_substitution
                   : positive_infinity_substitution;
}

int BlendComponent(int c, int a) {
  // We use white.
  float alpha = a / 255.0f;
  int white_blend = 255 - a;
  c -= white_blend;
  return static_cast<int>(c / alpha);
}

constexpr int RedChannel(RGBA32 color) {
  return (color >> 16) & 0xFF;
}

constexpr int GreenChannel(RGBA32 color) {
  return (color >> 8) & 0xFF;
}

constexpr int BlueChannel(RGBA32 color) {
  return color & 0xFF;
}

// originally moved here from the CSS parser
bool ParseHexColorInternal(std::u16string_view name,
                           const bindings::RuntimeFeatureSet& features,
                           Color& color) {
  if (name.size() != 3 && name.size() != 4 && name.size() != 6 &&
      name.size() != 8) {
    return false;
  }
  if ((name.size() == 4 || name.size() == 8) &&
      !features.IsEnabled(bindings::RuntimeFeature::kCSSHexAlphaColor)) {
    return false;
  }
  uint32_t value = 0;
  for (const char16_t c : name) {
    if (!base::IsHexDigit(c)) {
      return false;
    }
    value <<= 4;
    value |= base::HexDigitToInt(c);
  }
  if (name.size() == 6) {
    color = Color::FromRGBA32(0xFF000000 | value);
    return true;
  }
  if (name.size() == 8) {
    // We parsed the values into RGBA order, but the RGBA32 type
    // expects them to be in ARGB order, so we right rotate eight bits.
    color = Color::FromRGBA32(value << 24 | value >> 8);
    return true;
  }
  if (name.size() == 4) {
    // #abcd converts to ddaabbcc in RGBA32.
    color = Color::FromRGBA32((value & 0xF) << 28 | (value & 0xF) << 24 |
                              (value & 0xF000) << 8 | (value & 0xF000) << 4 |
                              (value & 0xF00) << 4 | (value & 0xF00) |
                              (value & 0xF0) | (value & 0xF0) >> 4);
    return true;
  }
  // #abc converts to #aabbcc
  color = Color::FromRGBA32(0xFF000000 | (value & 0xF00) << 12 |
                            (value & 0xF00) << 8 | (value & 0xF0) << 8 |
                            (value & 0xF0) << 4 | (value & 0xF) << 4 |
                            (value & 0xF));
  return true;
}

const NamedColor* FindNamedColor(std::u16string_view name) {
  std::array<char, 64> buffer;  // easily big enough for the longest color name
  if (name.size() > buffer.size() - 1) {
    return nullptr;
  }
  for (size_t i = 0; i < name.size(); ++i) {
    const char16_t c = name[i];
    if (!c || c > 0x7F) {
      return nullptr;
    }
    buffer[i] = base::ToLowerASCII(static_cast<char>(c));
  }
  return FindColor(std::string_view(buffer.data(), name.size()));
}

// Many of the Color::ColorSpaces can be represented by an SkColorSpace. This
// function will return the matrix and transfer function for those spaces, and
// will CHECK for all other spaces.
void GetSkColorSpaceParams(Color::ColorSpace color_space,
                           skcms::Matrix3x3& m,
                           skcms::TransferFunction& t) {
  switch (color_space) {
    case Color::ColorSpace::kSRGB:
      m = named_gamut::kSRGB;
      t = named_transfer_fn::kSRGB;
      return;
    case Color::ColorSpace::kSRGBLinear:
      m = named_gamut::kSRGB;
      t = named_transfer_fn::kLinear;
      return;
    case Color::ColorSpace::kDisplayP3:
      m = named_gamut::kDisplayP3;
      t = named_transfer_fn::kSRGB;
      return;
    case Color::ColorSpace::kDisplayP3Linear:
      m = named_gamut::kDisplayP3;
      t = named_transfer_fn::kLinear;
      return;
    case Color::ColorSpace::kA98RGB:
      m = named_gamut::kAdobeRGB;
      t = named_transfer_fn::k2Dot2;
      return;
    case Color::ColorSpace::kProPhotoRGB: {
      named_primaries::kProPhotoRGB.ToXYZD50(m);
      t = named_transfer_fn::kProPhotoRGB;
      return;
    }
    case Color::ColorSpace::kRec2020:
      m = named_gamut::kRec2020;
      t = named_transfer_fn::kRec2020;
      return;
    case Color::ColorSpace::kRec2100Linear:
      m = named_gamut::kRec2020;
      t = named_transfer_fn::kLinear;
      return;
    case Color::ColorSpace::kXYZD50:
      m = named_gamut::kXYZ;
      t = named_transfer_fn::kLinear;
      return;
    case Color::ColorSpace::kXYZD65: {
      constexpr float kD65_x = 0.3127f;
      constexpr float kD65_y = 0.3290f;
      skcms::SkcmsAdaptToXYZD50(kD65_x, kD65_y, m);
      t = named_transfer_fn::kLinear;
      return;
    }
    case Color::ColorSpace::kSRGBLegacy:
    case Color::ColorSpace::kLab:
    case Color::ColorSpace::kOklab:
    case Color::ColorSpace::kLch:
    case Color::ColorSpace::kOklch:
    case Color::ColorSpace::kHSL:
    case Color::ColorSpace::kHWB:
    case Color::ColorSpace::kNone:
      NOTREACHED();
  }
}

std::string NumberText(double value, int precision = 6) {
  return base::UTF16ToASCII(PrecisionNumberText(value, precision));
}

// ColorParamToString(), or none.
std::string ParamText(bool is_none, float param, bool is_percentage) {
  if (is_none) {
    return "none";
  }
  const std::string_view percent = is_percentage ? " * 1%" : "";
  if (is_percentage) {
    param *= 100;
  }
  // https://www.w3.org/TR/css-values-4/#calc-serialize
  if (isnan(param)) {
    return base::StrCat({"calc(NaN", percent, ")"});
  }
  if (isinf(param)) {
    return base::StrCat(
        {param < 0 ? "calc(-infinity" : "calc(infinity", percent, ")"});
  }
  return NumberText(param) + (is_percentage ? "%" : "");
}

// What follows the parameters, if the alpha is not 1.
std::string AlphaText(bool is_none, float alpha) {
  if (is_none) {
    return " / none";
  }
  return alpha == 1.0f ? "" : " / " + NumberText(alpha);
}

}  // namespace

RGBA32 Color::SkColor4f::ToSkColor() const {
  // Sk4f_toL32(): for the expected positive color values, the +0.5 before the
  // pin and cast effectively rounds to the nearest int without having to call
  // round() or lrint().
  auto to_byte = [](float v) {
    // A NaN, which a conversion of a huge channel can give, is 0, as SSE2's
    // and NEON's conversions give it.
    if (isnan(v)) {
      return RGBA32{0};
    }
    v = v * 255.f + 0.5f;
    v = std::min(std::max(v, 0.f), 255.f);
    return static_cast<RGBA32>(static_cast<uint8_t>(v));
  };
  return to_byte(a) << 24 | to_byte(r) << 16 | to_byte(g) << 8 | to_byte(b);
}

Color::Color(int r, int g, int b) {
  *this = FromRGB(r, g, b);
}

Color::Color(int r, int g, int b, int a) {
  *this = FromRGBA(r, g, b, a);
}

// static
Color Color::FromColorSpace(ColorSpace color_space,
                            std::optional<float> param0,
                            std::optional<float> param1,
                            std::optional<float> param2,
                            std::optional<float> alpha) {
  Color result;
  result.color_space_ = color_space;
  result.param0_is_none_ = !param0;
  result.param1_is_none_ = !param1;
  result.param2_is_none_ = !param2;
  result.alpha_is_none_ = !alpha;
  result.param0_ = param0.value_or(0.f);
  result.param1_ = param1.value_or(0.f);
  result.param2_ = param2.value_or(0.f);
  if (alpha) {
    // Alpha is clamped to the range [0,1], no matter what colorspace.
    result.alpha_ = std::clamp(alpha.value(), 0.f, 1.f);
  } else {
    result.alpha_ = 0.0f;
  }

  if (IsLightnessFirstComponent(color_space) && !isnan(result.param0_)) {
    // param0_ is lightness which cannot be negative or above 100%.
    // lab/lch have lightness in the range [0, 100].
    // oklab/okch have lightness in the range [0, 1].
    if (color_space == ColorSpace::kLab || color_space == ColorSpace::kLch) {
      result.param0_ = std::min(100.f, std::max(result.param0_, 0.f));
    } else {
      result.param0_ = std::min(1.f, std::max(result.param0_, 0.f));
    }
  }
  if (IsChromaSecondComponent(color_space)) {
    result.param1_ = std::max(result.param1_, 0.f);
  }

  return result;
}

// static
Color Color::FromHSLA(std::optional<float> h,
                      std::optional<float> s,
                      std::optional<float> l,
                      std::optional<float> a) {
  return FromColorSpace(ColorSpace::kHSL, h, s, l, a);
}

// static
Color Color::FromColorMix(Color::ColorSpace interpolation_space,
                          std::optional<HueInterpolationMethod> hue_method,
                          Color color1,
                          Color color2,
                          float percentage,
                          float alpha_multiplier) {
  DCHECK(alpha_multiplier >= 0.0f && alpha_multiplier <= 1.0f);
  Color result = InterpolateColors(interpolation_space, hue_method, color1,
                                   color2, percentage);

  result.alpha_ *= alpha_multiplier;
  return result;
}

// static
float Color::HueInterpolation(float value1,
                              float value2,
                              float percentage,
                              Color::HueInterpolationMethod hue_method) {
  DCHECK(value1 >= 0.0f && value1 < 360.0f) << value1;
  DCHECK(value2 >= 0.0f && value2 < 360.0f) << value2;
  // Adapt values of angles if needed, depending on the hue_method.
  switch (hue_method) {
    case HueInterpolationMethod::kShorter: {
      float diff = value2 - value1;
      if (diff > 180.0f) {
        value1 += 360.0f;
      } else if (diff < -180.0f) {
        value2 += 360.0f;
      }
      DCHECK(value2 - value1 >= -180.0f && value2 - value1 <= 180.0f);
    } break;
    case HueInterpolationMethod::kLonger: {
      float diff = value2 - value1;
      if (diff > 0.0f && diff < 180.0f) {
        value1 += 360.0f;
      } else if (diff > -180.0f && diff <= 0.0f) {
        value2 += 360.0f;
      }
      DCHECK((value2 - value1 >= -360.0f && value2 - value1 <= -180.0f) ||
             (value2 - value1 >= 180.0f && value2 - value1 <= 360.0f))
          << value2 - value1;
    } break;
    case HueInterpolationMethod::kIncreasing:
      if (value2 < value1)
        value2 += 360.0f;
      DCHECK(value2 - value1 >= 0.0f && value2 - value1 < 360.0f);
      break;
    case HueInterpolationMethod::kDecreasing:
      if (value1 < value2)
        value1 += 360.0f;
      DCHECK(-360.0f < value2 - value1 && value2 - value1 <= 0.f);
      break;
  }
  return AngleToUnitCircleDegrees(Blend(value1, value2, percentage));
}

std::array<bool, 3> Color::GetAnalogousMissingComponents(
    Color::ColorSpace interpolation_space) const {
  DCHECK_NE(color_space_, interpolation_space);

  auto is_rgb_or_xyz = [](ColorSpace color_space) {
    return color_space == ColorSpace::kSRGB ||
           color_space == ColorSpace::kSRGBLinear ||
           color_space == ColorSpace::kDisplayP3 ||
           color_space == ColorSpace::kDisplayP3Linear ||
           color_space == ColorSpace::kA98RGB ||
           color_space == ColorSpace::kProPhotoRGB ||
           color_space == ColorSpace::kRec2020 ||
           color_space == ColorSpace::kRec2100Linear ||
           color_space == ColorSpace::kXYZD50 ||
           color_space == ColorSpace::kXYZD65 ||
           color_space == ColorSpace::kSRGBLegacy;
  };
  auto is_lab = [](ColorSpace color_space) {
    return color_space == ColorSpace::kLab || color_space == ColorSpace::kOklab;
  };
  auto is_lch = [](ColorSpace color_space) {
    return color_space == ColorSpace::kLch || color_space == ColorSpace::kOklch;
  };

  const bool param0_is_none = Param0IsNone();
  const bool param1_is_none = Param1IsNone();
  const bool param2_is_none = Param2IsNone();

  // If all color components are missing in the source space, they should be
  // missing in the destination space as well.
  if (param0_is_none && param1_is_none && param2_is_none) {
    return {param0_is_none, param1_is_none, param2_is_none};
  }

  switch (color_space_) {
    case ColorSpace::kSRGB:
    case ColorSpace::kSRGBLinear:
    case ColorSpace::kDisplayP3:
    case ColorSpace::kDisplayP3Linear:
    case ColorSpace::kA98RGB:
    case ColorSpace::kProPhotoRGB:
    case ColorSpace::kRec2020:
    case ColorSpace::kRec2100Linear:
    case ColorSpace::kXYZD50:
    case ColorSpace::kXYZD65:
    case ColorSpace::kSRGBLegacy:
      // Between RGB/XYZ spaces all components are analogous and in the same
      // order.
      if (is_rgb_or_xyz(interpolation_space)) {
        return {param0_is_none, param1_is_none, param2_is_none};
      }
      break;
    case ColorSpace::kLab:
    case ColorSpace::kOklab:
      // *Lab -> *Lab
      if (is_lab(interpolation_space)) {
        return {param0_is_none, param1_is_none, param2_is_none};
      }
      // Lightness carries forward to *lch (component 0).
      if (is_lch(interpolation_space)) {
        // The analogous set is a and b.
        const bool analogous_set_missing = param1_is_none && param2_is_none;
        return {param0_is_none, analogous_set_missing, analogous_set_missing};
      }
      // Lightness carries forward to hsl (component 2).
      if (interpolation_space == ColorSpace::kHSL) {
        // The analogous set is a and b.
        const bool analogous_set_missing = param1_is_none && param2_is_none;
        return {analogous_set_missing, analogous_set_missing, param0_is_none};
      }
      break;
    case ColorSpace::kLch:
    case ColorSpace::kOklch:
      // *Lch -> *Lch
      if (is_lch(interpolation_space)) {
        return {param0_is_none, param1_is_none, param2_is_none};
      }
      // All components carry forward to hsl, swapping component 0 with
      // component 2.
      if (interpolation_space == ColorSpace::kHSL) {
        return {param2_is_none, param1_is_none, param0_is_none};
      }
      // Hue carry forward to hwb, swapping component 0 with component 2.
      if (interpolation_space == ColorSpace::kHWB) {
        // The analogous set is L and C.
        const bool analogous_set_missing = param0_is_none && param1_is_none;
        return {param2_is_none, analogous_set_missing, analogous_set_missing};
      }
      // Lightness carries forward to *Lab (component 0).
      if (is_lab(interpolation_space)) {
        // The analogous set is C and H.
        const bool analogous_set_missing = param1_is_none && param2_is_none;
        return {param0_is_none, analogous_set_missing, analogous_set_missing};
      }
      break;
    case ColorSpace::kHSL:
      // All components carry forward to *Lch, swapping component 0 with
      // component 2.
      if (is_lch(interpolation_space)) {
        return {param2_is_none, param1_is_none, param0_is_none};
      }
      // Lightness carries forward to *Lab (component 0).
      if (is_lab(interpolation_space)) {
        // The analogous set is H and S.
        const bool analogous_set_missing = param0_is_none && param1_is_none;
        return {param2_is_none, analogous_set_missing, analogous_set_missing};
      }
      // Hue carries forward to hwb (component 0).
      if (interpolation_space == ColorSpace::kHWB) {
        // The analogous set is S and L.
        const bool analogous_set_missing = param1_is_none && param2_is_none;
        return {param0_is_none, analogous_set_missing, analogous_set_missing};
      }
      break;
    case ColorSpace::kHWB:
      // Hue carries forward to hsl (component 0).
      if (interpolation_space == ColorSpace::kHSL) {
        // The analogous set is W and B.
        const bool analogous_set_missing = param1_is_none && param2_is_none;
        return {param0_is_none, analogous_set_missing, analogous_set_missing};
      }
      // Hue carries forward to *Lch (component 2).
      if (is_lch(interpolation_space)) {
        // The analogous set is W and B.
        const bool analogous_set_missing = param1_is_none && param2_is_none;
        return {analogous_set_missing, analogous_set_missing, param0_is_none};
      }
      break;
    case ColorSpace::kNone:
      break;
  }
  // There are no analogous components.
  return {};
}

void Color::CarryForwardAnalogousMissingComponents(
    const std::array<bool, 3>& missing_components) {
  if (missing_components[0]) {
    param0_ = 0;
    param0_is_none_ = true;
  }
  if (missing_components[1]) {
    param1_ = 0;
    param1_is_none_ = true;
  }
  if (missing_components[2]) {
    param2_ = 0;
    param2_is_none_ = true;
  }
}

// static
void Color::SubstituteMissingParameters(Color& color1, Color& color2) {
  auto substitute = [&](float Color::* value, bool Color::* is_none) {
    if (color1.*is_none == color2.*is_none) {
      return;
    }
    Color& missing = color1.*is_none ? color1 : color2;
    const Color& other = color1.*is_none ? color2 : color1;
    missing.*value = other.*value;
    missing.*is_none = false;
  };
  DCHECK(color1.color_space_ == color2.color_space_);
  substitute(&Color::param0_, &Color::param0_is_none_);
  substitute(&Color::param1_, &Color::param1_is_none_);
  substitute(&Color::param2_, &Color::param2_is_none_);
  substitute(&Color::alpha_, &Color::alpha_is_none_);
}

// static
Color Color::InterpolateColors(Color::ColorSpace interpolation_space,
                               std::optional<HueInterpolationMethod> hue_method,
                               Color color1,
                               Color color2,
                               float percentage) {
  color1.ConvertToColorSpaceForInterpolation(interpolation_space);
  color2.ConvertToColorSpaceForInterpolation(interpolation_space);

  SubstituteMissingParameters(color1, color2);

  float alpha1 = color1.PremultiplyColor();
  float alpha2 = color2.PremultiplyColor();

  if (!hue_method.has_value()) {
    // https://www.w3.org/TR/css-color-4/#hue-interpolation
    // Unless otherwise specified, if no specific hue interpolation algorithm
    // is selected by the host syntax, the default is shorter.
    hue_method = HueInterpolationMethod::kShorter;
  }

  std::optional<float> param0 =
      (color1.param0_is_none_ && color2.param0_is_none_)
          ? std::optional<float>(std::nullopt)
      : (interpolation_space == ColorSpace::kHSL ||
         interpolation_space == ColorSpace::kHWB)
          ? HueInterpolation(color1.param0_, color2.param0_, percentage,
                             hue_method.value())
          : Blend(color1.param0_, color2.param0_, percentage);

  std::optional<float> param1 =
      (color1.param1_is_none_ && color2.param1_is_none_)
          ? std::optional<float>(std::nullopt)
          : Blend(color1.param1_, color2.param1_, percentage);

  std::optional<float> param2 =
      (color1.param2_is_none_ && color2.param2_is_none_)
          ? std::optional<float>(std::nullopt)
      : (IsChromaSecondComponent(interpolation_space))
          ? HueInterpolation(color1.param2_, color2.param2_, percentage,
                             hue_method.value())
          : Blend(color1.param2_, color2.param2_, percentage);

  std::optional<float> alpha = (color1.alpha_is_none_ && color2.alpha_is_none_)
                                   ? std::optional<float>(std::nullopt)
                                   : Blend(alpha1, alpha2, percentage);

  Color result =
      FromColorSpace(interpolation_space, param0, param1, param2, alpha);

  result.UnpremultiplyColor();

  return result;
}
std::tuple<float, float, float> Color::ToSRGB() const {
  switch (color_space_) {
    case ColorSpace::kSRGB:
      return std::make_tuple(param0_, param1_, param2_);
    case ColorSpace::kSRGBLegacy:
      return gfx::SRGBLegacyToSRGB(param0_, param1_, param2_);
    case ColorSpace::kSRGBLinear: {
      // Several SVG rendering tests expect the inaccurate results from this
      // formulation and need to be rebaselined.
      // https://crbug.com/450045076
      skcms::TransferFunction tf_inv;
      skcms::SkcmsTransferFunctionInvert(named_transfer_fn::kSRGB, tf_inv);
      return std::make_tuple(skcms::SkcmsTransferFunctionEval(tf_inv, param0_),
                             skcms::SkcmsTransferFunctionEval(tf_inv, param1_),
                             skcms::SkcmsTransferFunctionEval(tf_inv, param2_));
    }
    case ColorSpace::kHSL:
      return gfx::HSLToSRGB(param0_, param1_, param2_);
    case ColorSpace::kHWB:
      return gfx::HWBToSRGB(param0_, param1_, param2_);

    case ColorSpace::kDisplayP3:
    case ColorSpace::kDisplayP3Linear:
    case ColorSpace::kA98RGB:
    case ColorSpace::kProPhotoRGB:
    case ColorSpace::kRec2020:
    case ColorSpace::kRec2100Linear:
    case ColorSpace::kXYZD50:
    case ColorSpace::kXYZD65:
    case ColorSpace::kLab:
    case ColorSpace::kOklab:
    case ColorSpace::kLch:
    case ColorSpace::kOklch: {
      // All remaining spaces go through XYZD50.
      auto [x, y, z] = ToXYZD50();
      return gfx::XYZD50ToSRGB(x, y, z);
    }
    case ColorSpace::kNone:
      return std::make_tuple(0.f, 0.f, 0.f);
  }
}

std::tuple<float, float, float> Color::ToXYZD50() const {
  switch (color_space_) {
    case ColorSpace::kSRGBLegacy: {
      auto [r, g, b] = gfx::SRGBLegacyToSRGB(param0_, param1_, param2_);
      return gfx::SRGBToXYZD50(r, g, b);
    }
    case ColorSpace::kSRGB:
    case ColorSpace::kSRGBLinear:
    case ColorSpace::kDisplayP3:
    case ColorSpace::kDisplayP3Linear:
    case ColorSpace::kA98RGB:
    case ColorSpace::kProPhotoRGB:
    case ColorSpace::kRec2020:
    case ColorSpace::kRec2100Linear:
    case ColorSpace::kXYZD50:
    case ColorSpace::kXYZD65: {
      skcms::Matrix3x3 m;
      skcms::TransferFunction t;
      GetSkColorSpaceParams(color_space_, m, t);
      skcms::Vector3 c{{param0_, param1_, param2_}};
      c = skcms::TransferFunctionApply(t, c);
      c = skcms::Matrix3x3Apply(m, c);
      return std::make_tuple(c.vals[0], c.vals[1], c.vals[2]);
    }
    case ColorSpace::kLab:
      return gfx::LabToXYZD50(param0_, param1_, param2_);
    case ColorSpace::kOklab:
      return gfx::OklabToXYZD50(param0_, param1_, param2_);
    case ColorSpace::kLch: {
      auto [l, a, b] = gfx::LchToLab(param0_, param1_, param2_);
      return gfx::LabToXYZD50(l, a, b);
    }
    case ColorSpace::kOklch: {
      auto [l, a, b] = gfx::LchToLab(param0_, param1_, param2_);
      return gfx::OklabToXYZD50(l, a, b);
    }
    case ColorSpace::kHSL: {
      auto [r, g, b] = gfx::HSLToSRGB(param0_, param1_, param2_);
      return gfx::SRGBToXYZD50(r, g, b);
    }
    case ColorSpace::kHWB: {
      auto [r, g, b] = gfx::HWBToSRGB(param0_, param1_, param2_);
      return gfx::SRGBToXYZD50(r, g, b);
    }
    case ColorSpace::kNone:
      NOTREACHED();
  }
}

// https://www.w3.org/TR/css-color-4/#missing:
// "[Except for interpolations] a missing component behaves as a zero value, in
// the appropriate unit for that component: 0, 0%, or 0deg. This includes
// rendering the color directly, converting it to another color space,
// performing computations on the color component values, etc."
// So we simply turn "none"s into zeros here. Note that this does not happen for
// interpolations.
void Color::ResolveMissingComponents() {
  if (param0_is_none_) {
    param0_ = 0;
    param0_is_none_ = false;
  }
  if (param1_is_none_) {
    param1_ = 0;
    param1_is_none_ = false;
  }
  if (param2_is_none_) {
    param2_ = 0;
    param2_is_none_ = false;
  }
}

void Color::ConvertToColorSpace(ColorSpace destination_color_space,
                                bool resolve_missing_components) {
  if (color_space_ == destination_color_space) {
    return;
  }

  if (resolve_missing_components) {
    ResolveMissingComponents();
  }

  switch (destination_color_space) {
    case ColorSpace::kXYZD65:
    case ColorSpace::kXYZD50:
    case ColorSpace::kSRGBLinear:
    case ColorSpace::kDisplayP3:
    case ColorSpace::kDisplayP3Linear:
    case ColorSpace::kA98RGB:
    case ColorSpace::kProPhotoRGB:
    case ColorSpace::kRec2020:
    case ColorSpace::kRec2100Linear: {
      skcms::Matrix3x3 m;
      skcms::TransferFunction t;
      GetSkColorSpaceParams(destination_color_space, m, t);
      auto [x, y, z] = ToXYZD50();
      skcms::Vector3 c({x, y, z});
      c = skcms::Matrix3x3ApplyInverse(m, c);
      c = skcms::TransferFunctionApplyInverse(t, c);
      param0_ = c.vals[0];
      param1_ = c.vals[1];
      param2_ = c.vals[2];
      break;
    }
    case ColorSpace::kLab:
      if (color_space_ == ColorSpace::kLch) {
        std::tie(param0_, param1_, param2_) =
            gfx::LchToLab(param0_, param1_, param2_);
      } else {
        auto [x, y, z] = ToXYZD50();
        std::tie(param0_, param1_, param2_) = gfx::XYZD50ToLab(x, y, z);
      }
      break;
    case ColorSpace::kOklab:
    // As per CSS Color 4 Spec, "If the host syntax does not define what color
    // space interpolation should take place in, it defaults to OKLab".
    // (https://www.w3.org/TR/css-color-4/#interpolation-space)
    case ColorSpace::kNone:
      if (color_space_ == ColorSpace::kOklch) {
        std::tie(param0_, param1_, param2_) =
            gfx::LchToLab(param0_, param1_, param2_);
      } else if (color_space_ != ColorSpace::kOklab) {
        auto [x, y, z] = ToXYZD50();
        std::tie(param0_, param1_, param2_) = gfx::XYZD50ToOklab(x, y, z);
      }
      break;
    case ColorSpace::kLch:
      // Conversion to lch is done through lab.
      // https://www.w3.org/TR/css-color-4/#lab-to-lch
      if (color_space_ == ColorSpace::kLab) {
        std::tie(param0_, param1_, param2_) =
            gfx::LabToLch(param0_, param1_, param2_);
      } else {
        auto [x, y, z] = ToXYZD50();
        auto [l, a, b] = gfx::XYZD50ToLab(x, y, z);
        std::tie(param0_, param1_, param2_) = gfx::LabToLch(l, a, b);
      }
      param2_ = AngleToUnitCircleDegrees(param2_);

      // Hue component is powerless for achromatic colors.
      if (param1_ <= kAchromaticChromaThreshold) {
        param2_is_none_ = true;
      }
      break;
    case ColorSpace::kOklch:
      if (color_space_ == ColorSpace::kOklab) {
        std::tie(param0_, param1_, param2_) =
            gfx::LabToLch(param0_, param1_, param2_);
      } else {
        auto [x, y, z] = ToXYZD50();
        auto [l, a, b] = gfx::XYZD50ToOklab(x, y, z);
        std::tie(param0_, param1_, param2_) = gfx::LabToLch(l, a, b);
        param2_ = AngleToUnitCircleDegrees(param2_);
      }

      // Hue component is powerless for achromatic colors.
      if (param1_ <= kAchromaticChromaThreshold) {
        param2_is_none_ = true;
      }
      break;
    case ColorSpace::kSRGB:
      std::tie(param0_, param1_, param2_) = ToSRGB();
      break;
    case ColorSpace::kSRGBLegacy:
      std::tie(param0_, param1_, param2_) = ToSRGB();
      std::tie(param0_, param1_, param2_) =
          gfx::SRGBToSRGBLegacy(param0_, param1_, param2_);
      break;
    case ColorSpace::kHSL:
      std::tie(param0_, param1_, param2_) = ToSRGB();
      std::tie(param0_, param1_, param2_) =
          gfx::SRGBToHSL(param0_, param1_, param2_);

      // Hue component is powerless for achromatic (s==0) colors.
      if (param1_ == 0) {
        param0_is_none_ = true;
      }
      break;
    case ColorSpace::kHWB:
      std::tie(param0_, param1_, param2_) = ToSRGB();
      std::tie(param0_, param1_, param2_) =
          gfx::SRGBToHWB(param0_, param1_, param2_);

      // Hue component is powerless for achromatic colors.
      if (param1_ + param2_ >= 1) {
        param0_is_none_ = true;
      }
      break;
  }

  if (destination_color_space == ColorSpace::kNone) {
    color_space_ = ColorSpace::kOklab;
  } else {
    color_space_ = destination_color_space;
  }
}

void Color::ConvertToColorSpaceForInterpolation(
    ColorSpace destination_color_space) {
  if (color_space_ == destination_color_space) {
    return;
  }

  // https://www.w3.org/TR/css-color-4/#missing:
  // When interpolating colors, missing components do not behave as zero values
  // for color space conversions.
  // https://www.w3.org/TR/css-color-4/#interpolation:
  // 1. Checking the two colors for analogous components which will be
  // carried forward.
  auto analogous = GetAnalogousMissingComponents(destination_color_space);
  // 2. Converting them to a given color space which will be referred to as
  // the interpolation color space below.
  ConvertToColorSpace(destination_color_space);
  // 3. (If required) Re-inserting carried-forward values in the converted
  // colors.
  CarryForwardAnalogousMissingComponents(analogous);
}

Color::SkColor4f Color::ToSkColor4f() const {
  // Chrome's kBakedGamutMapping is off by default.
  auto [r, g, b] = ToSRGB();
  return SkColor4f{r, g, b, alpha_};
}

float Color::PremultiplyColor() {
  // By the spec (https://www.w3.org/TR/css-color-4/#interpolation) Hue values
  // are not premultiplied, and if alpha is none, the color premultiplied value
  // is the same as unpremultiplied.
  if (alpha_is_none_)
    return alpha_;
  float alpha = alpha_;
  if (color_space_ != ColorSpace::kHSL && color_space_ != ColorSpace::kHWB)
    param0_ = param0_ * alpha_;
  param1_ = param1_ * alpha_;
  if (!IsChromaSecondComponent(color_space_)) {
    param2_ = param2_ * alpha_;
  }
  alpha_ = 1.0f;
  return alpha;
}

void Color::UnpremultiplyColor() {
  // By the spec (https://www.w3.org/TR/css-color-4/#interpolation) Hue values
  // are not premultiplied, and if alpha is none, the color premultiplied value
  // is the same as unpremultiplied.
  if (alpha_is_none_ || alpha_ == 0.0f)
    return;

  if (color_space_ != ColorSpace::kHSL && color_space_ != ColorSpace::kHWB)
    param0_ = param0_ / alpha_;
  param1_ = param1_ / alpha_;
  if (!IsChromaSecondComponent(color_space_)) {
    param2_ = param2_ / alpha_;
  }
}

void Color::ResolveNonFiniteValues() {
  // calc(NaN) and calc(Infinity) need to be serialized for colors at parse
  // time, but eventually their true values need to be computed. calc(NaN) will
  // always become zero and +/-infinity become the upper/lower bound of the
  // channel, respectively, if it exists.
  // Crucially, this function does not clamp channels that are finite, this is
  // to allow for things like blending out-of-gamut colors.
  // See: https://github.com/w3c/csswg-drafts/issues/8629

  // Lightness is clamped to [0, 100].
  if (IsLightnessFirstComponent(color_space_)) {
    param0_ = ResolveNonFiniteChannel(param0_, 0.0f, 100.0f);
  }

  // Chroma cannot be negative.
  if (IsChromaSecondComponent(color_space_) && isinf(param1_) &&
      param1_ < 0.0f) {
    param1_ = 0.0f;
  }

  // Legacy sRGB does not respresent out-of-gamut colors.
  if (color_space_ == ColorSpace::kSRGBLegacy) {
    param0_ = ResolveNonFiniteChannel(param0_, 0.0f, 1.0f);
    param1_ = ResolveNonFiniteChannel(param1_, 0.0f, 1.0f);
    param2_ = ResolveNonFiniteChannel(param2_, 0.0f, 1.0f);
  }

  // Parsed values are `calc(NaN)` but computed values are 0 for NaN.
  param0_ = isnan(param0_) ? 0.0f : param0_;
  param1_ = isnan(param1_) ? 0.0f : param1_;
  param2_ = isnan(param2_) ? 0.0f : param2_;
  alpha_ = ResolveNonFiniteChannel(alpha_, 0.0f, 1.0f);
}

int Color::Red() const {
  return RedChannel(Rgb());
}
int Color::Green() const {
  return GreenChannel(Rgb());
}
int Color::Blue() const {
  return BlueChannel(Rgb());
}

RGBA32 Color::Rgb() const {
  return ToSkColor4f().ToSkColor();
}

// static
bool Color::ParseHexColor(std::u16string_view name,
                          const bindings::RuntimeFeatureSet& features,
                          Color& color) {
  return ParseHexColorInternal(name, features, color);
}

// static
bool Color::IsPredefinedColorSpace(ColorSpace color_space) {
  switch (color_space) {
    case ColorSpace::kSRGB:
    case ColorSpace::kSRGBLinear:
    case ColorSpace::kDisplayP3:
    case ColorSpace::kDisplayP3Linear:
    case ColorSpace::kA98RGB:
    case ColorSpace::kProPhotoRGB:
    case ColorSpace::kRec2020:
    case ColorSpace::kRec2100Linear:
    case ColorSpace::kXYZD50:
    case ColorSpace::kXYZD65:
      return true;
    case ColorSpace::kSRGBLegacy:
    case ColorSpace::kLab:
    case ColorSpace::kOklab:
    case ColorSpace::kLch:
    case ColorSpace::kOklch:
    case ColorSpace::kHSL:
    case ColorSpace::kHWB:
    case ColorSpace::kNone:
      return false;
  }
}

// static
std::string_view Color::ColorSpaceToString(ColorSpace color_space) {
  switch (color_space) {
    case ColorSpace::kSRGB:
      return "srgb";
    case ColorSpace::kSRGBLinear:
      return "srgb-linear";
    case ColorSpace::kDisplayP3:
      return "display-p3";
    case ColorSpace::kDisplayP3Linear:
      return "display-p3-linear";
    case ColorSpace::kA98RGB:
      return "a98-rgb";
    case ColorSpace::kProPhotoRGB:
      return "prophoto-rgb";
    case ColorSpace::kRec2020:
      return "rec2020";
    case ColorSpace::kRec2100Linear:
      return "rec2100-linear";
    case ColorSpace::kXYZD50:
      return "xyz-d50";
    case ColorSpace::kXYZD65:
      return "xyz-d65";
    case ColorSpace::kLab:
      return "lab";
    case ColorSpace::kOklab:
      return "oklab";
    case ColorSpace::kLch:
      return "lch";
    case ColorSpace::kOklch:
      return "oklch";
    case ColorSpace::kSRGBLegacy:
      return "rgb";
    case ColorSpace::kHSL:
      return "hsl";
    case ColorSpace::kHWB:
      return "hwb";
    case ColorSpace::kNone:
      NOTREACHED();
  }
}

// static
std::string Color::SerializeInterpolationSpace(
    ColorSpace color_space,
    HueInterpolationMethod hue_interpolation_method) {
  std::string result(color_space == ColorSpace::kSRGBLegacy
                         ? ColorSpaceToString(ColorSpace::kSRGB)
                         : ColorSpaceToString(color_space));
  if (ColorSpaceHasHue(color_space)) {
    switch (hue_interpolation_method) {
      case HueInterpolationMethod::kDecreasing:
        result += " decreasing hue";
        break;
      case HueInterpolationMethod::kIncreasing:
        result += " increasing hue";
        break;
      case HueInterpolationMethod::kLonger:
        result += " longer hue";
        break;
      // Shorter is the default value and does not get serialized
      case HueInterpolationMethod::kShorter:
        break;
    }
  }
  return result;
}

std::u16string Color::SerializeAsCanvasColor() const {
  if (IsOpaque() && IsLegacyColorSpace(color_space_)) {
    return base::ASCIIToUTF16(
        base::StringPrintf("#%02x%02x%02x", Red(), Green(), Blue()));
  }
  return SerializeAsCssColor();
}

std::u16string Color::SerializeAsCssColor() const {
  if (IsLegacyColorSpace(color_space_)) {
    if (!HasNoneParams()) {
      return base::ASCIIToUTF16(SerializeLegacyColorAsCssColor());
    }
    if (color_space_ != ColorSpace::kSRGBLegacy) {
      return base::ASCIIToUTF16(SerializeModernHslAndHwb());
    }
    // A missing parameter stays missing.
    Color srgb = *this;
    std::tie(srgb.param0_, srgb.param1_, srgb.param2_) = ToSRGB();
    srgb.color_space_ = ColorSpace::kSRGB;
    return base::ASCIIToUTF16(srgb.SerializeInternal());
  }
  return base::ASCIIToUTF16(SerializeInternal());
}

std::string Color::SerializeLegacyColorAsCssColor() const {
  constexpr float kEpsilon = 1e-07;
  float r = param0_;
  float g = param1_;
  float b = param2_;
  if (color_space_ != ColorSpace::kSRGBLegacy) {
    // Legacy color channels get serialized with integers in the range [0,255].
    // Channels that have a value of exactly 0.5 can get incorrectly rounded
    // down to 127 when being converted to an integer. Add a small epsilon to
    // avoid this. See crbug.com/1425856.
    std::tie(r, g, b) = ToSRGB();
    std::tie(r, g, b) =
        gfx::SRGBToSRGBLegacy(r + kEpsilon, g + kEpsilon, b + kEpsilon);
  }
  const auto channel = [](float value) {
    return NumberText(round(std::clamp<double>(value, 0.0, 255.0)));
  };
  std::string result =
      base::StrCat({IsOpaque() && isfinite(alpha_) ? "rgb(" : "rgba(",
                    channel(r), ", ", channel(g), ", ", channel(b)});
  if (!IsOpaque()) {
    // See <alphavalue> section in
    // https://www.w3.org/TR/cssom/#serializing-css-values
    // First we need an 8-bit integer alpha to begin the algorithm described in
    // the link above.
    const int int_alpha = static_cast<int>(
        std::clamp(round((alpha_ + kEpsilon) * 255.0), 0.0, 255.0));
    // If there exists a two decimal float in [0,1] that is exactly equal to the
    // integer we calculated above, used that.
    const float two_decimal_rounded_alpha =
        round(int_alpha * 100.0 / 255.0) / 100.0;
    result += ", ";
    if (round(two_decimal_rounded_alpha * 255) == int_alpha) {
      result += NumberText(two_decimal_rounded_alpha, 2);
    } else {
      // Otherwise, round to 3 decimals.
      const float three_decimal_rounded_alpha =
          round(int_alpha * 1000.0 / 255.0) / 1000.0;
      result += NumberText(three_decimal_rounded_alpha, 3);
    }
  }
  result += ')';
  return result;
}

std::string Color::SerializeModernHslAndHwb() const {
  return base::StrCat(
      {ColorSpaceToString(color_space_), "(",
       ParamText(param0_is_none_, param0_, /*is_percentage=*/false), " ",
       ParamText(param1_is_none_, param1_, /*is_percentage=*/true), " ",
       ParamText(param2_is_none_, param2_, /*is_percentage=*/true),
       AlphaText(alpha_is_none_, alpha_), ")"});
}

std::string Color::SerializeInternal() const {
  const std::string_view space = ColorSpaceToString(color_space_);
  return base::StrCat(
      {IsLightnessFirstComponent(color_space_)
           ? base::StrCat({space, "("})
           : base::StrCat({"color(", space, " "}),
       ParamText(param0_is_none_, param0_, /*is_percentage=*/false), " ",
       ParamText(param1_is_none_, param1_, /*is_percentage=*/false), " ",
       ParamText(param2_is_none_, param2_, /*is_percentage=*/false),
       AlphaText(alpha_is_none_, alpha_), ")"});
}

bool Color::SetNamedColor(std::u16string_view name) {
  const NamedColor* found_color = FindNamedColor(name);
  *this =
      found_color ? Color::FromRGBA32(found_color->argb_value) : kTransparent;
  return found_color;
}

Color Color::BlendWithWhite() const {
  // If the color contains alpha already, we leave it alone.
  if (!IsOpaque()) {
    return *this;
  }

  Color new_color;
  for (int alpha = kCStartAlpha; alpha <= kCEndAlpha;
       alpha += kCAlphaIncrement) {
    // We have a solid color.  Convert to an equivalent color that looks the
    // same when blended with white at the current alpha.  Try using less
    // transparency if the numbers end up being negative.
    int r = BlendComponent(Red(), alpha);
    int g = BlendComponent(Green(), alpha);
    int b = BlendComponent(Blue(), alpha);

    new_color = Color(r, g, b, alpha);

    if (r >= 0 && g >= 0 && b >= 0) {
      break;
    }
  }
  return new_color;
}

}  // namespace mitto
