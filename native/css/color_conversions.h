// Copyright 2012 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright 2018 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/modules/skcms/LICENSE of Chromium's source
// tree.
//
// Copyright 2016 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// The conversions between color spaces that Blink's Color makes (color.h),
// as ui/gfx/color_conversions.cc has them, with the pieces of skcms and Skia
// that they read: 3x3 matrices, transfer functions and the named gamuts and
// transfer functions of Skia's color spaces. The Runtime has no Skia, so
// these carry skcms's own code, its approximations of powf() among it, where
// Blink calls skcms itself, and skia/ext's accurate forms where Blink calls
// those.
//
// Upstream: ui/gfx/color_conversions.cc
// Upstream: skia/ext/skcms_ext.cc
// Upstream: third_party/skia/modules/skcms/skcms.cc
// Upstream: third_party/skia/include/core/SkColorSpace.h

#ifndef MITTO_CSS_COLOR_CONVERSIONS_H_
#define MITTO_CSS_COLOR_CONVERSIONS_H_

#include <array>
#include <tuple>

namespace mitto {

namespace skcms {

// skcms_Matrix3x3, by rows.
struct Matrix3x3 {
  std::array<std::array<float, 3>, 3> vals;
};

// skcms_TransferFunction: y = (ax + b)^g + e for x >= d, and cx + f below.
struct TransferFunction {
  float g;
  float a;
  float b;
  float c;
  float d;
  float e;
  float f;
};

struct Vector3 {
  std::array<float, 3> vals;
};

// skcms's own, with its approximations of powf(), as Blink's Color calls them
// for sRGB-linear.
float SkcmsTransferFunctionEval(const TransferFunction& tf, float x);
bool SkcmsTransferFunctionInvert(const TransferFunction& src,
                                 TransferFunction& dst);
bool SkcmsMatrix3x3Invert(const Matrix3x3& src, Matrix3x3& dst);
Matrix3x3 SkcmsMatrix3x3Concat(const Matrix3x3& a, const Matrix3x3& b);
bool SkcmsAdaptToXYZD50(float wx, float wy, Matrix3x3& to_xyz_d50);
bool SkcmsPrimariesToXYZD50(float rx,
                            float ry,
                            float gx,
                            float gy,
                            float bx,
                            float by,
                            float wx,
                            float wy,
                            Matrix3x3& to_xyz_d50);

// skia/ext's, with std's math.
Vector3 Matrix3x3Apply(const Matrix3x3& m, const Vector3& v);
// The inverse of `m` applied to `v`, which CHECKs that `m` has one.
Vector3 Matrix3x3ApplyInverse(const Matrix3x3& m, const Vector3& v);
Vector3 TransferFunctionApply(const TransferFunction& tf, const Vector3& v);
// The inverse of `tf` applied to `v`, which CHECKs that `tf` has one.
Vector3 TransferFunctionApplyInverse(const TransferFunction& tf,
                                     const Vector3& v);

}  // namespace skcms

// Skia's SkNamedGamut: each gamut's matrix to XYZ D50.
namespace named_gamut {

// SkFixedToFloat() of the ICC's 16.16 fixed-point values.
constexpr float FixedToFloat(int x) {
  return x * 1.52587890625e-5f;
}

inline constexpr skcms::Matrix3x3 kSRGB = {{{
    {FixedToFloat(0x6FA2), FixedToFloat(0x6299), FixedToFloat(0x24A0)},
    {FixedToFloat(0x38F5), FixedToFloat(0xB785), FixedToFloat(0x0F84)},
    {FixedToFloat(0x0390), FixedToFloat(0x18DA), FixedToFloat(0xB6CF)},
}}};

inline constexpr skcms::Matrix3x3 kAdobeRGB = {{{
    {FixedToFloat(0x9c18), FixedToFloat(0x348d), FixedToFloat(0x2631)},
    {FixedToFloat(0x4fa5), FixedToFloat(0xa02c), FixedToFloat(0x102f)},
    {FixedToFloat(0x04fc), FixedToFloat(0x0f95), FixedToFloat(0xbe9c)},
}}};

inline constexpr skcms::Matrix3x3 kDisplayP3 = {{{
    {0.515102f, 0.291965f, 0.157153f},
    {0.241182f, 0.692236f, 0.0665819f},
    {-0.00104941f, 0.0418818f, 0.784378f},
}}};

inline constexpr skcms::Matrix3x3 kRec2020 = {{{
    {0.673459f, 0.165661f, 0.125100f},
    {0.279033f, 0.675338f, 0.0456288f},
    {-0.00193139f, 0.0299794f, 0.797162f},
}}};

inline constexpr skcms::Matrix3x3 kXYZ = {{{
    {1.0f, 0.0f, 0.0f},
    {0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 1.0f},
}}};

}  // namespace named_gamut

// Skia's SkNamedTransferFn.
namespace named_transfer_fn {

inline constexpr skcms::TransferFunction kSRGB = {
    2.4f,
    static_cast<float>(1 / 1.055),
    static_cast<float>(0.055 / 1.055),
    static_cast<float>(1 / 12.92),
    0.04045f,
    0.0f,
    0.0f};
inline constexpr skcms::TransferFunction k2Dot2 = {2.2f, 1.0f, 0.0f, 0.0f,
                                                   0.0f, 0.0f, 0.0f};
inline constexpr skcms::TransferFunction kRec2020 = {
    2.22222f, 0.909672f, 0.0903276f, 0.222222f, 0.0812429f, 0, 0};
inline constexpr skcms::TransferFunction kLinear = {1.0f, 1.0f, 0.0f, 0.0f,
                                                    0.0f, 0.0f, 0.0f};
inline constexpr skcms::TransferFunction kProPhotoRGB = {1.8f, 1.0f, 0.0f, 0.0f,
                                                         0.0f, 0.0f, 0.0f};

}  // namespace named_transfer_fn

// Skia's SkNamedPrimaries: the chromaticities of a gamut's primaries and
// white point.
namespace named_primaries {

struct Primaries {
  float rx;
  float ry;
  float gx;
  float gy;
  float bx;
  float by;
  float wx;
  float wy;

  // SkColorSpacePrimaries::toXYZD50().
  bool ToXYZD50(skcms::Matrix3x3& to_xyz_d50) const;
};

// https://www.w3.org/TR/css-color-4/#predefined-prophoto-rgb
inline constexpr Primaries kProPhotoRGB = {
    0.7347f, 0.2653f, 0.1596f, 0.8404f, 0.0366f, 0.0001f, 0.34567f, 0.35850f};

}  // namespace named_primaries

// ui/gfx's conversions.
namespace gfx {

std::tuple<float, float, float> LabToXYZD50(float l, float a, float b);
std::tuple<float, float, float> XYZD50ToLab(float x, float y, float z);
// Oklab to XYZ D50, without the gamut mapping that Chrome's
// kBakedGamutMapping, off by default, adds.
std::tuple<float, float, float> OklabToXYZD50(float l, float a, float b);
std::tuple<float, float, float> XYZD50ToOklab(float x, float y, float z);
std::tuple<float, float, float> LchToLab(float l, float c, float h);
// The hue is in degrees, from -180 to 180.
std::tuple<float, float, float> LabToLch(float l, float a, float b);
std::tuple<float, float, float> SRGBLegacyToSRGB(float r, float g, float b);
std::tuple<float, float, float> SRGBToSRGBLegacy(float r, float g, float b);
std::tuple<float, float, float> XYZD50ToSRGB(float x, float y, float z);
std::tuple<float, float, float> SRGBToXYZD50(float r, float g, float b);
std::tuple<float, float, float> HSLToSRGB(float h, float s, float l);
std::tuple<float, float, float> SRGBToHSL(float r, float g, float b);
std::tuple<float, float, float> HWBToSRGB(float h, float w, float b);
std::tuple<float, float, float> SRGBToHWB(float r, float g, float b);

}  // namespace gfx

}  // namespace mitto

#endif  // MITTO_CSS_COLOR_CONVERSIONS_H_
