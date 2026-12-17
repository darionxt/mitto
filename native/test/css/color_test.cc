// Copyright (c) 2022, Google Inc. All rights reserved.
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
//     * Neither the name of Google Inc. nor the names of its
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
// The tests of colors as numbers: how two of them mix and what one is in
// another color space. They are Blink's, of what color.h lets a caller do.
//
// Upstream: third_party/blink/renderer/platform/graphics/color_test.cc

#include "mitto/css/color.h"

#include <cmath>
#include <optional>
#include <string>

#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using ColorSpace = Color::ColorSpace;
using HueMethod = Color::HueInterpolationMethod;

Color MakeColor(ColorSpace space,
                std::optional<float> param0,
                std::optional<float> param1,
                std::optional<float> param2,
                std::optional<float> alpha = 1.0f) {
  return Color::FromColorSpace(space, param0, param1, param2, alpha);
}

Color Srgb(float r, float g, float b, float a) {
  return MakeColor(ColorSpace::kSRGB, r, g, b, a);
}

unit_test::Check CheckColorNear(const Color& actual,
                                const Color& expected,
                                float tolerance,
                                const char* file,
                                int line) {
  const auto near = [tolerance](float a, float b) {
    return std::abs(a - b) <= tolerance;
  };
  const bool passed = actual == expected ||
                      (actual.GetColorSpace() == expected.GetColorSpace() &&
                       near(actual.Param0(), expected.Param0()) &&
                       near(actual.Param1(), expected.Param1()) &&
                       near(actual.Param2(), expected.Param2()) &&
                       near(actual.Alpha(), expected.Alpha()) &&
                       actual.Param0IsNone() == expected.Param0IsNone() &&
                       actual.Param1IsNone() == expected.Param1IsNone() &&
                       actual.Param2IsNone() == expected.Param2IsNone() &&
                       actual.AlphaIsNone() == expected.AlphaIsNone());
  return unit_test::Check(
      passed,
      passed
          ? std::string()
          : unit_test::DescribeBoth("are near:", actual.SerializeAsCssColor(),
                                    expected.SerializeAsCssColor()),
      file, line);
}

#define EXPECT_COLOR_NEAR(a, b, tolerance) \
  CheckColorNear(a, b, tolerance, __FILE__, __LINE__)

}  // namespace

TEST(BlinkColor, ColorMixSameColorSpace) {
  struct ColorMixTest {
    ColorSpace mix_space;
    std::optional<HueMethod> hue_method;
    Color color_left;
    Color color_right;
    float percentage_right;
    float alpha_multiplier;
    Color color_expected;
  };
  const ColorMixTest color_mix_tests[] = {
      {ColorSpace::kSRGB, std::nullopt, Srgb(1.0f, 0.0f, 0.0f, 1.0f),
       Srgb(0.0f, 1.0f, 0.0f, 1.0f), 0.5f, 1.0f, Srgb(0.5f, 0.5f, 0.0f, 1.0f)},
      {ColorSpace::kSRGB, std::nullopt,
       MakeColor(ColorSpace::kRec2020, 0.7919771358198009f,
                 0.23097568481079767f, 0.07376147493817597f, 1.0f),
       MakeColor(ColorSpace::kLab, 87.81853633115202f, -79.27108223854806f,
                 80.99459785152247f, 1.0f),
       0.5f, 1.0f, Srgb(0.5f, 0.5f, 0.0f, 1.0f)},
      {ColorSpace::kSRGB, std::nullopt, Srgb(1.0f, 0.0f, 0.0f, 1.0f),
       Srgb(0.0f, 1.0f, 0.0f, 1.0f), 0.25f, 0.5f,
       Srgb(0.75f, 0.25f, 0.0f, 0.5f)},
      // Value obtained form the spec https://www.w3.org/TR/css-color-5/.
      {ColorSpace::kSRGB, std::nullopt, Srgb(1.0f, 0.0f, 0.0f, 0.7f),
       Srgb(0.0f, 1.0f, 0.0f, 0.2f), 0.75f, 1.0f,
       Srgb(0.53846f, 0.46154f, 0.0f, 0.325f)}};

  for (const ColorMixTest& test : color_mix_tests) {
    const Color result = Color::FromColorMix(
        test.mix_space, test.hue_method, test.color_left, test.color_right,
        test.percentage_right, test.alpha_multiplier);
    EXPECT_COLOR_NEAR(result, test.color_expected, 0.001f);
  }
}

TEST(BlinkColor, ColorMixNone) {
  const Color color1 =
      MakeColor(ColorSpace::kXYZD50, std::nullopt, 0.5f, std::nullopt);
  const Color color2 =
      MakeColor(ColorSpace::kXYZD50, std::nullopt, std::nullopt, 0.7f);

  const Color result = Color::FromColorMix(ColorSpace::kXYZD50, std::nullopt,
                                           color1, color2, 0.5f, 1.0f);

  EXPECT_TRUE(result ==
              MakeColor(ColorSpace::kXYZD50, std::nullopt, 0.5f, 0.7f));
}

TEST(BlinkColor, ColorInterpolation) {
  struct ColorsTest {
    Color color1;
    Color color2;
    ColorSpace space;
    std::optional<HueMethod> hue_method;
    float percentage;
    Color expected;
  };

  // Tests extracted from the CSS Color 4 spec, among others.
  // https://csswg.sesse.net/css-color-4/#interpolation-alpha
  const ColorsTest colors_test[] = {
      {MakeColor(ColorSpace::kSRGB, std::nullopt, 0.12f, 0.98f, 1.0f),
       MakeColor(ColorSpace::kSRGB, 0.62f, 0.26f, 0.64f, 1.0f),
       ColorSpace::kSRGB, std::nullopt, 0.5f,
       MakeColor(ColorSpace::kSRGB, 0.62f, 0.19f, 0.81f, 1.0f)},

      {MakeColor(ColorSpace::kHSL, std::nullopt, 0.5f, 0.5f, 1.0f),
       MakeColor(ColorSpace::kHSL, 180.0f, 0.1f, 0.1f, 1.0f), ColorSpace::kHSL,
       std::nullopt, 0.5f,
       MakeColor(ColorSpace::kHSL, 180.0f, 0.3f, 0.3f, 1.0f)},

      {MakeColor(ColorSpace::kHWB, std::nullopt, 0.5f, 0.5f, 1.0f),
       MakeColor(ColorSpace::kHWB, 180.0f, 0.1f, 0.1f, 1.0f), ColorSpace::kHWB,
       std::nullopt, 0.5f,
       MakeColor(ColorSpace::kHWB, 180.0f, 0.3f, 0.3f, 1.0f)},

      {MakeColor(ColorSpace::kSRGB, 0.5f, std::nullopt, 1.0f, 1.0f),
       MakeColor(ColorSpace::kSRGB, 1.0f, 0.5f, 0.0f, 1.0f), ColorSpace::kSRGB,
       std::nullopt, 0.5f,
       MakeColor(ColorSpace::kSRGB, 0.75f, 0.5f, 0.5f, 1.0f)},

      {MakeColor(ColorSpace::kSRGB, .5f, 0.0f, 0.0f, std::nullopt),
       MakeColor(ColorSpace::kSRGB, 1.f, 0.5f, 1.0f, 1.0f), ColorSpace::kSRGB,
       std::nullopt, 0.5f,
       MakeColor(ColorSpace::kSRGB, 0.75f, 0.25f, 0.5f, 1.0f)},

      {MakeColor(ColorSpace::kSRGB, 0.24f, 0.12f, 0.98f, 0.4f),
       MakeColor(ColorSpace::kSRGB, 0.62f, 0.26f, 0.64f, 0.6f),
       ColorSpace::kSRGB, std::nullopt, 0.5f,
       MakeColor(ColorSpace::kSRGB, 0.468f, 0.204f, 0.776f, 0.5f)},

      {MakeColor(ColorSpace::kSRGB, 0.76f, 0.62f, 0.03f, 0.4f),
       MakeColor(ColorSpace::kDisplayP3, 0.84f, 0.19f, 0.72f, 0.6f),
       ColorSpace::kLab, std::nullopt, 0.5f,
       MakeColor(ColorSpace::kLab, 58.873f, 51.552f, 7.108f, 0.5f)},

      {MakeColor(ColorSpace::kSRGB, 0.76f, 0.62f, 0.03f, 0.4f),
       MakeColor(ColorSpace::kDisplayP3, 0.84f, 0.19f, 0.72f, 0.6f),
       ColorSpace::kLch, HueMethod::kShorter, 0.5f,
       MakeColor(ColorSpace::kLch, 58.873f, 81.126f, 31.82f, 0.5f)}};

  for (const ColorsTest& test : colors_test) {
    EXPECT_COLOR_NEAR(
        Color::InterpolateColors(test.space, test.hue_method, test.color1,
                                 test.color2, test.percentage),
        test.expected, 0.01f);
  }
}

TEST(BlinkColor, HueInterpolation) {
  struct HueTest {
    float value1;
    float value2;
    float percentage;
    HueMethod method;
    float expected;
  };
  const HueTest hue_tests[] = {
      {60.0f, 330.0f, 0.0f, HueMethod::kShorter, 60.0f},
      {60.0f, 330.0f, 1.0f, HueMethod::kShorter, 330.0f},
      {60.0f, 330.0f, 0.7f, HueMethod::kShorter, 357.0f},
      {60.0f, 330.0f, 0.0f, HueMethod::kLonger, 60.0f},
      {60.0f, 330.0f, 1.0f, HueMethod::kLonger, 330.0f},
      {60.0f, 330.0f, 0.7f, HueMethod::kLonger, 249.0f},
      {60.0f, 330.0f, 0.0f, HueMethod::kIncreasing, 60.0f},
      {60.0f, 330.0f, 1.0f, HueMethod::kIncreasing, 330.0f},
      {60.0f, 330.0f, 0.7f, HueMethod::kIncreasing, 249.0f},
      {60.0f, 330.0f, 0.0f, HueMethod::kDecreasing, 60.0f},
      {60.0f, 330.0f, 1.0f, HueMethod::kDecreasing, 330.0f},
      {60.0f, 330.0f, 0.7f, HueMethod::kDecreasing, 357.0f},
      {60.0f, 90.0f, 0.0f, HueMethod::kShorter, 60.0f},
      {60.0f, 90.0f, 1.0f, HueMethod::kShorter, 90.0f},
      {60.0f, 90.0f, 0.7f, HueMethod::kShorter, 81.0f},
      {60.0f, 90.0f, 0.0f, HueMethod::kLonger, 60.0f},
      {60.0f, 90.0f, 1.0f, HueMethod::kLonger, 90.0f},
      {60.0f, 90.0f, 0.7f, HueMethod::kLonger, 189.0f},
      {60.0f, 90.0f, 0.0f, HueMethod::kIncreasing, 60.0f},
      {60.0f, 90.0f, 1.0f, HueMethod::kIncreasing, 90.0f},
      {60.0f, 90.0f, 0.7f, HueMethod::kIncreasing, 81.0f},
      {60.0f, 90.0f, 0.0f, HueMethod::kDecreasing, 60.0f},
      {60.0f, 90.0f, 1.0f, HueMethod::kDecreasing, 90.0f},
      {60.0f, 90.0f, 0.7f, HueMethod::kDecreasing, 189.0f},
  };

  for (const HueTest& test : hue_tests) {
    for (const ColorSpace space : {ColorSpace::kHSL, ColorSpace::kHWB}) {
      EXPECT_COLOR_NEAR(
          Color::InterpolateColors(
              space, test.method, MakeColor(space, test.value1, 0.5f, 0.25f),
              MakeColor(space, test.value2, 0.5f, 0.25f), test.percentage),
          MakeColor(space, test.expected, 0.5f, 0.25f), 0.01f);
    }
    for (const ColorSpace space : {ColorSpace::kLch, ColorSpace::kOklch}) {
      EXPECT_COLOR_NEAR(
          Color::InterpolateColors(
              space, test.method, MakeColor(space, 0.5f, 0.25f, test.value1),
              MakeColor(space, 0.5f, 0.25f, test.value2), test.percentage),
          MakeColor(space, 0.5f, 0.25f, test.expected), 0.01f);
    }
  }
}

// The hue of an oklab color in oklch may be negative, which changes the way
// around the circle. The expected hues are Chrome 157's.
TEST(BlinkColor, HueInterpolationFromOklab) {
  struct HueTest {
    float hue;
    HueMethod method;
    float expected;
  };
  const HueTest hue_tests[] = {
      {350.0f, HueMethod::kIncreasing, 152.5f},
      {350.0f, HueMethod::kDecreasing, 332.5f},
      {200.0f, HueMethod::kLonger, 77.5f},
      {200.0f, HueMethod::kShorter, 257.5f},
  };
  const Color oklab = MakeColor(ColorSpace::kOklab, 0.5f, 0.1f, -0.1f);
  const float chroma = std::hypot(0.1f, 0.1f);
  for (const HueTest& test : hue_tests) {
    EXPECT_COLOR_NEAR(
        Color::InterpolateColors(
            ColorSpace::kOklch, test.method, oklab,
            MakeColor(ColorSpace::kOklch, 0.5f, chroma, test.hue), 0.5f),
        MakeColor(ColorSpace::kOklch, 0.5f, chroma, test.expected), 0.01f);
  }
  EXPECT_COLOR_NEAR(
      Color::InterpolateColors(
          ColorSpace::kOklch, HueMethod::kIncreasing,
          MakeColor(ColorSpace::kOklch, 0.5f, chroma, 350.0f), oklab, 0.5f),
      MakeColor(ColorSpace::kOklch, 0.5f, chroma, 332.5f), 0.01f);
}

TEST(BlinkColor, ConvertToColorSpace) {
  struct ColorConversionTest {
    Color input_color;
    ColorSpace destination_color_space;
    Color expected_color;
  };
  const ColorConversionTest conversion_tests[] = {
      {MakeColor(ColorSpace::kSRGB, 0.25f, 0.5f, 0.75f), ColorSpace::kDisplayP3,
       MakeColor(ColorSpace::kDisplayP3, 0.313084f, 0.494041f, 0.730118f)},

      {MakeColor(ColorSpace::kDisplayP3, 0.25f, 0.5f, 0.75f), ColorSpace::kSRGB,
       MakeColor(ColorSpace::kSRGB, 0.123874f, 0.507355f, 0.771198f)},

      {MakeColor(ColorSpace::kSRGB, 0.25f, 0.5f, 0.75f), ColorSpace::kA98RGB,
       MakeColor(ColorSpace::kA98RGB, 0.346851f, 0.496124f, 0.736271f)},

      {MakeColor(ColorSpace::kA98RGB, 0.25f, 0.5f, 0.75f), ColorSpace::kSRGB,
       MakeColor(ColorSpace::kSRGB, -0.153808f, 0.503925f, 0.763874f)},

      {MakeColor(ColorSpace::kSRGB, 0.25f, 0.5f, 0.75f),
       ColorSpace::kProPhotoRGB,
       MakeColor(ColorSpace::kProPhotoRGB, 0.374905f, 0.416401f, 0.663692f)},

      {MakeColor(ColorSpace::kProPhotoRGB, 0.25f, 0.5f, 0.75f),
       ColorSpace::kSRGB,
       MakeColor(ColorSpace::kSRGB, -0.510605f, 0.612396f, 0.825333f)},

      {MakeColor(ColorSpace::kSRGB, 0.25f, 0.5f, 0.75f), ColorSpace::kRec2020,
       MakeColor(ColorSpace::kRec2020, 0.331976f, 0.440887f, 0.696358f)},

      {MakeColor(ColorSpace::kRec2020, 0.25f, 0.5f, 0.75f), ColorSpace::kSRGB,
       MakeColor(ColorSpace::kSRGB, -0.280102f, 0.565536f, 0.79958f)},
  };

  for (const ColorConversionTest& test : conversion_tests) {
    Color color = test.input_color;
    color.ConvertToColorSpace(test.destination_color_space);
    EXPECT_COLOR_NEAR(color, test.expected_color, 0.001f);
  }
}

TEST(BlinkColor, CarryForwardAnalogousMissingComponents) {
  struct TestCase {
    ColorSpace interpolation_space;
    Color input_color;
    Color expected_color;
  };

  // Analogous components:
  // Category     Components
  // Reds         r,x
  // Greens       g,y
  // Blues        b,z
  // Lightness    L
  // Colorfulness C, S
  // Hue          H
  // Opponent a   a
  // Opponent b   b
  const TestCase tests[] = {
      {
          // rgb(none none none) -> xyz(none none none)
          ColorSpace::kXYZD50,
          MakeColor(ColorSpace::kSRGB, std::nullopt, std::nullopt,
                    std::nullopt),
          MakeColor(ColorSpace::kXYZD50, std::nullopt, std::nullopt,
                    std::nullopt),
      },
      {
          // rgb(none 1 2) -> xyz(none ...)
          ColorSpace::kXYZD50,
          MakeColor(ColorSpace::kSRGB, std::nullopt, 1, 2),
          MakeColor(ColorSpace::kXYZD50, std::nullopt, 1.0171882f, 3.6346194f),
      },
      {
          // rgb(1 none 2) -> xyz(... none ...)
          ColorSpace::kXYZD50,
          MakeColor(ColorSpace::kSRGB, 1, std::nullopt, 2),
          MakeColor(ColorSpace::kXYZD50, 1.145f, std::nullopt, 3.551f),
      },
      {
          // rgb(1 2 none) -> xyz(... none)
          ColorSpace::kXYZD50,
          MakeColor(ColorSpace::kSRGB, 1, 2, std::nullopt),
          MakeColor(ColorSpace::kXYZD50, 2.3440469f, 3.7738409f, std::nullopt),
      },
      {
          // rgb(none none none) -> lch(none none none)
          ColorSpace::kLch,
          MakeColor(ColorSpace::kSRGB, std::nullopt, std::nullopt,
                    std::nullopt),
          MakeColor(ColorSpace::kLch, std::nullopt, std::nullopt, std::nullopt),
      },
      {
          // rgb(none none none) -> lab(none none none)
          ColorSpace::kLab,
          MakeColor(ColorSpace::kSRGB, std::nullopt, std::nullopt,
                    std::nullopt),
          MakeColor(ColorSpace::kLab, std::nullopt, std::nullopt, std::nullopt),
      },
      {
          // rgb(0 0 0) -> lch(0 0 none)
          ColorSpace::kLch,
          MakeColor(ColorSpace::kSRGB, 0, 0, 0),
          MakeColor(ColorSpace::kLch, 0, 0, std::nullopt),
      },
      {
          // lch(none ...) -> lab(none ...)
          ColorSpace::kLab,
          MakeColor(ColorSpace::kLch, std::nullopt, 0, 0),
          MakeColor(ColorSpace::kLab, std::nullopt, 0, 0),
      },
      {
          // lch(none none none) -> oklch(none none none)
          ColorSpace::kOklch,
          MakeColor(ColorSpace::kLch, std::nullopt, std::nullopt, std::nullopt),
          MakeColor(ColorSpace::kOklch, std::nullopt, std::nullopt,
                    std::nullopt),
      },
      {
          // lch(none ...) -> oklch(none ...)
          ColorSpace::kOklch,
          MakeColor(ColorSpace::kLch, std::nullopt, 1, 1),
          MakeColor(ColorSpace::kOklch, std::nullopt, 0.099f, 357.811f),
      },
      {
          // lab(none ...) -> lch(none ...)
          ColorSpace::kLch,
          MakeColor(ColorSpace::kLab, std::nullopt, 1, 1),
          MakeColor(ColorSpace::kLch, std::nullopt, 1.414f, 45.0f),
      },
      {
          // lab(none none none) -> oklab(none none none)
          ColorSpace::kOklab,
          MakeColor(ColorSpace::kLab, std::nullopt, std::nullopt, std::nullopt),
          MakeColor(ColorSpace::kOklab, std::nullopt, std::nullopt,
                    std::nullopt),
      },
      {
          // lab(none ...) -> oklab(none ...)
          ColorSpace::kOklab,
          MakeColor(ColorSpace::kLab, std::nullopt, 0, 0),
          MakeColor(ColorSpace::kOklab, std::nullopt, 0, 0),
      },
      {
          // lch(none none none) -> hsl(none none none)
          ColorSpace::kHSL,
          MakeColor(ColorSpace::kLch, std::nullopt, std::nullopt, std::nullopt),
          MakeColor(ColorSpace::kHSL, std::nullopt, std::nullopt, std::nullopt),
      },
      {
          // lch(0 0 none) -> hsl(none 0 0)
          ColorSpace::kHSL,
          MakeColor(ColorSpace::kLch, 0, 0, std::nullopt),
          MakeColor(ColorSpace::kHSL, std::nullopt, 0, 0),
      },
      {
          // lch(none 1 1) -> hsl(... none)
          ColorSpace::kHSL,
          MakeColor(ColorSpace::kLch, std::nullopt, 1, 1),
          MakeColor(ColorSpace::kHSL, 345.488f, 1.902f, std::nullopt),
      },
      {
          // lch(1 none 1) -> hsl(... none ...)
          ColorSpace::kHSL,
          MakeColor(ColorSpace::kLch, 1, std::nullopt, 1),
          MakeColor(ColorSpace::kHSL, 161.869f, std::nullopt, 0.0143f),
      },
      {
          // lch(none 1 1) -> hsl(... none)
          ColorSpace::kHSL,
          MakeColor(ColorSpace::kLch, std::nullopt, 1, 1),
          MakeColor(ColorSpace::kHSL, 345.488f, 1.902f, std::nullopt),
      },
      {
          // lch(none 0 0) -> hsl(none 0 none)
          ColorSpace::kHSL,
          MakeColor(ColorSpace::kLch, std::nullopt, 0, 0),
          MakeColor(ColorSpace::kHSL, std::nullopt, 0, std::nullopt),
      },
      {
          // hsl(none none 0) -> hwb(none ...)
          ColorSpace::kHWB,
          MakeColor(ColorSpace::kHSL, std::nullopt, std::nullopt, 0),
          MakeColor(ColorSpace::kHWB, std::nullopt, 0, 1),
      },
      {
          // hsl(none 0 none) -> lab(none ...)
          ColorSpace::kLab,
          MakeColor(ColorSpace::kHSL, std::nullopt, 0, std::nullopt),
          MakeColor(ColorSpace::kLab, std::nullopt, 0, 0),
      },
      {
          // hsl(none none none) -> lch(none none none)
          ColorSpace::kLch,
          MakeColor(ColorSpace::kHSL, std::nullopt, std::nullopt, std::nullopt),
          MakeColor(ColorSpace::kLch, std::nullopt, std::nullopt, std::nullopt),
      },
      {
          // hsl(none none 1) -> lch(... none none)
          ColorSpace::kLch,
          MakeColor(ColorSpace::kHSL, std::nullopt, std::nullopt, 1),
          MakeColor(ColorSpace::kLch, 99.999f, std::nullopt, std::nullopt),
      },
      {
          // hsl(0 none 1) -> lch(... none none)
          ColorSpace::kLch,
          MakeColor(ColorSpace::kHSL, 0, std::nullopt, 1),
          MakeColor(ColorSpace::kLch, 99.999f, std::nullopt, std::nullopt),
      },
      {
          // hwb(none none 0) -> hsl(none ...)
          ColorSpace::kHSL,
          MakeColor(ColorSpace::kHWB, std::nullopt, std::nullopt, 0),
          MakeColor(ColorSpace::kHSL, std::nullopt, 1, 0.5f),
      },
      {
          // hwb(none none 1) -> lch(... none)
          ColorSpace::kLch,
          MakeColor(ColorSpace::kHWB, std::nullopt, std::nullopt, 1),
          MakeColor(ColorSpace::kLch, 0, 0, std::nullopt),
      },
      {
          // hwb(none 1 0) -> rgb(...)
          ColorSpace::kSRGB,
          MakeColor(ColorSpace::kHWB, std::nullopt, 1, 0),
          MakeColor(ColorSpace::kSRGB, 1, 1, 1),
      },
  };

  for (const TestCase& test : tests) {
    EXPECT_COLOR_NEAR(
        Color::InterpolateColors(test.interpolation_space, std::nullopt,
                                 test.input_color, test.input_color, 0),
        test.expected_color, 0.0005f);
  }
}

TEST(BlinkColor, ResolveMissingComponents) {
  // A conversion to another color space counts a missing component as 0, and
  // keeps a missing alpha.
  Color color = MakeColor(ColorSpace::kSRGB, std::nullopt, 0.2f, std::nullopt,
                          std::nullopt);
  color.ConvertToColorSpace(ColorSpace::kSRGBLegacy);
  EXPECT_COLOR_NEAR(color,
                    MakeColor(ColorSpace::kSRGBLegacy, 0, 51, 0, std::nullopt),
                    0.001f);
}

TEST(BlinkColor, SubstituteMissingParameters) {
  const Color srgb = MakeColor(ColorSpace::kSRGB, 0.5f, 0.6f, 0.7f, 0.8f);
  const auto mix = [&srgb](const Color& color) {
    return Color::InterpolateColors(ColorSpace::kSRGB, std::nullopt, color,
                                    srgb, 0);
  };

  // A missing component takes the other color's.
  EXPECT_COLOR_NEAR(
      mix(MakeColor(ColorSpace::kSRGB, std::nullopt, 0.2f, 0.3f, 0.4f)),
      MakeColor(ColorSpace::kSRGB, 0.5f, 0.2f, 0.3f, 0.4f), 0.0005f);
  EXPECT_COLOR_NEAR(
      mix(MakeColor(ColorSpace::kSRGB, 0.1f, std::nullopt, 0.3f, 0.4f)),
      MakeColor(ColorSpace::kSRGB, 0.1f, 0.6f, 0.3f, 0.4f), 0.0005f);
  EXPECT_COLOR_NEAR(
      mix(MakeColor(ColorSpace::kSRGB, 0.1f, 0.2f, std::nullopt, 0.4f)),
      MakeColor(ColorSpace::kSRGB, 0.1f, 0.2f, 0.7f, 0.4f), 0.0005f);
  EXPECT_COLOR_NEAR(
      mix(MakeColor(ColorSpace::kSRGB, 0.1f, 0.2f, 0.3f, std::nullopt)),
      MakeColor(ColorSpace::kSRGB, 0.1f, 0.2f, 0.3f, 0.8f), 0.0005f);

  // One that both lack stays missing.
  const Color no_green =
      MakeColor(ColorSpace::kSRGB, 0.1f, std::nullopt, 0.3f, 0.4f);
  EXPECT_COLOR_NEAR(Color::InterpolateColors(ColorSpace::kSRGB, std::nullopt,
                                             no_green, no_green, 0.5f),
                    no_green, 0.0005f);
}

}  // namespace mitto
