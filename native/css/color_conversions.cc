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
// Upstream: ui/gfx/color_conversions.cc
// Upstream: skia/ext/skcms_ext.cc
// Upstream: third_party/skia/modules/skcms/skcms.cc

#include "mitto/css/color_conversions.h"

#include <float.h>
#include <limits.h>
#include <stdint.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

#include "base/bit_cast.h"
#include "base/check.h"
#include "base/numerics/angle_conversions.h"

namespace mitto {

namespace skcms {

namespace {

// skcms's INFINITY_.
constexpr float kInfinity = std::numeric_limits<float>::infinity();

float floorf_(float x) {
  float roundtrip = static_cast<float>(static_cast<int>(x));
  return roundtrip > x ? roundtrip - 1 : roundtrip;
}

float fabsf_(float x) {
  return x < 0 ? -x : x;
}

float log2f_(float x) {
  // The first approximation of log2(x) is its exponent 'e', minus 127.
  int32_t bits = base::bit_cast<int32_t>(x);

  float e = static_cast<float>(bits) * (1.0f / (1 << 23));

  // If we use the mantissa too we can refine the error signficantly.
  int32_t m_bits = (bits & 0x007fffff) | 0x3f000000;
  float m = base::bit_cast<float>(m_bits);

  return (e - 124.225514990f - 1.498030302f * m -
          1.725879990f / (0.3520887068f + m));
}

float exp2f_(float x) {
  if (x > 128.0f) {
    return kInfinity;
  } else if (x < -127.0f) {
    return 0.0f;
  }
  float fract = x - floorf_(x);

  float fbits =
      (1.0f * (1 << 23)) * (x + 121.274057500f - 1.490129070f * fract +
                            27.728023300f / (4.84252568f - fract));

  // Before we cast fbits to int32_t, check for out of range values to pacify
  // UBSAN. INT_MAX is not exactly representable as a float, so exclude it as
  // effectively infinite. Negative values are effectively underflow - we'll
  // end up returning a (different) negative value, which makes no sense. So
  // clamp to zero.
  if (fbits >= static_cast<float>(INT_MAX)) {
    return kInfinity;
  } else if (fbits < 0) {
    return 0;
  }

  int32_t bits = static_cast<int32_t>(fbits);
  return base::bit_cast<float>(bits);
}

float powf_(float x, float y) {
  if (x <= 0.f) {
    return 0.f;
  }
  if (x == 1.f) {
    return 1.f;
  }
  return exp2f_(log2f_(x) * y);
}

bool isfinitef_(float x) {
  return 0 == x * 0;
}

bool is_zero_to_one(float x) {
  return 0 <= x && x <= 1;
}

// classify() of an sRGBish transfer function, the only kind that Blink's
// Color reads: whether it is one.
bool IsSRGBish(const TransferFunction& tf) {
  // Negative "g" is mapped to enum values of the other kinds.
  if (tf.g < 0) {
    return false;
  }
  // Basic soundness checks for sRGBish transfer functions.
  return isfinitef_(tf.a + tf.b + tf.c + tf.d + tf.e + tf.f + tf.g)
         // a,c,d,g should be non-negative to make any sense.
         && tf.a >= 0 && tf.c >= 0 && tf.d >= 0 &&
         tf.g >= 0
         // Raising a negative value to a fractional tf->g produces complex
         // numbers.
         && tf.a * tf.d + tf.b >= 0;
}

Vector3 mv_mul(const Matrix3x3& m, const Vector3& v) {
  Vector3 dst = {{0, 0, 0}};
  for (size_t row = 0; row < 3; ++row) {
    dst.vals[row] = m.vals[row][0] * v.vals[0] + m.vals[row][1] * v.vals[1] +
                    m.vals[row][2] * v.vals[2];
  }
  return dst;
}

// skia/ext's TransferFunction_eval(): skcms_TransferFunction_eval() with std's
// math instead of the inaccurate approximations.
// https://crbug.com/450045076
float TransferFunctionEval(const TransferFunction& fn, float x) {
  const float sign = x < 0 ? -1 : 1;
  const float abs_x = std::abs(x);
  if (abs_x <= fn.d) {
    return sign * (fn.c * abs_x + fn.f);
  }
  float base = std::max(fn.a * abs_x + fn.b, 0.f);
  if (fn.g == 1.f) {
    return sign * (base + fn.e);
  }
  return sign * (std::pow(base, fn.g) + fn.e);
}

// This is a direct copy-paste of skcms_TransferFunction_invert, but with the
// std math functions instead of the inaccurate approximations.
bool TransferFunctionInvert(const TransferFunction& src,
                            TransferFunction& inv) {
  inv = TransferFunction({0, 0, 0, 0, 0, 0, 0});
  float d_l = src.c * src.d + src.f,
        d_r = std::pow(src.a * src.d + src.b, src.g) + src.e;
  if (std::abs(d_l - d_r) > 1 / 512.0f) {
    return false;
  }
  inv.d = d_l;
  if (inv.d > 0) {
    inv.c = 1.0f / src.c;
    inv.f = -src.f / src.c;
  }
  float k = std::pow(src.a, -src.g);
  inv.g = 1.0f / src.g;
  inv.a = k;
  inv.b = -k * src.e;
  inv.e = -src.b / src.a;
  if (inv.a < 0) {
    return false;
  }
  if (inv.a * inv.d + inv.b < 0) {
    inv.b = -inv.a * inv.d;
  }
  float s = TransferFunctionEval(src, 1.0f);
  if (!std::isfinite(s)) {
    return false;
  }
  float sign = s < 0 ? -1.0f : 1.0f;
  s *= sign;
  if (s < inv.d) {
    inv.f = 1.0f - sign * inv.c * s;
  } else {
    inv.e = 1.0f - sign * std::pow(inv.a * s + inv.b, inv.g);
  }
  return true;
}

bool Equal(const TransferFunction& a, const TransferFunction& b) {
  return a.a == b.a && a.b == b.b && a.c == b.c && a.d == b.d && a.e == b.e &&
         a.f == b.f && a.g == b.g;
}

bool Equal(const Matrix3x3& a, const Matrix3x3& b) {
  return a.vals == b.vals;
}

}  // namespace

float SkcmsTransferFunctionEval(const TransferFunction& tf, float x) {
  float sign = x < 0 ? -1.0f : 1.0f;
  x *= sign;

  if (!IsSRGBish(tf)) {
    return 0;
  }
  return sign *
         (x < tf.d ? tf.c * x + tf.f : powf_(tf.a * x + tf.b, tf.g) + tf.e);
}

bool SkcmsTransferFunctionInvert(const TransferFunction& src,
                                 TransferFunction& dst) {
  if (!IsSRGBish(src)) {
    return false;
  }

  // We're inverting this function, solving for x in terms of y.
  //   y = (cx + f)         x < d
  //       (ax + b)^g + e   x ≥ d
  // The inverse of this function can be expressed in the same piecewise form.
  TransferFunction inv = {0, 0, 0, 0, 0, 0, 0};

  // We'll start by finding the new threshold inv.d.
  // In principle we should be able to find that by solving for y at x=d from
  // either side. (If those two d values aren't the same, it's a discontinuous
  // transfer function.)
  float d_l = src.c * src.d + src.f,
        d_r = powf_(src.a * src.d + src.b, src.g) + src.e;
  if (fabsf_(d_l - d_r) > 1 / 512.0f) {
    return false;
  }
  inv.d = d_l;  // TODO(mtklein): better in practice to choose d_r?

  // When d=0, the linear section collapses to a point.  We leave c,d,f all
  // zero in that case.
  if (inv.d > 0) {
    // Inverting the linear section is pretty straightfoward:
    //        y       = cx + f
    //        y - f   = cx
    //   (1/c)y - f/c = x
    inv.c = 1.0f / src.c;
    inv.f = -src.f / src.c;
  }

  // The interesting part is inverting the nonlinear section:
  //         y                = (ax + b)^g + e.
  //         y - e            = (ax + b)^g
  //        (y - e)^1/g       =  ax + b
  //        (y - e)^1/g - b   =  ax
  //   (1/a)(y - e)^1/g - b/a =   x
  //
  // To make that fit our form, we need to move the (1/a) term inside the
  // exponentiation:
  //   let k = (1/a)^g
  //   (1/a)( y -  e)^1/g - b/a = x
  //        (ky - ke)^1/g - b/a = x

  float k = powf_(src.a, -src.g);  // (1/a)^g == a^-g
  inv.g = 1.0f / src.g;
  inv.a = k;
  inv.b = -k * src.e;
  inv.e = -src.b / src.a;

  // We need to enforce the same constraints here that we do when fitting a
  // curve, a >= 0 and ad+b >= 0.  These constraints are checked by classify(),
  // so they're true of the source function if we're here.

  // Just like when fitting the curve, there's really no way to rescue a < 0.
  if (inv.a < 0) {
    return false;
  }
  // On the other hand we can rescue an ad+b that's gone slightly negative
  // here.
  if (inv.a * inv.d + inv.b < 0) {
    inv.b = -inv.a * inv.d;
  }

  // That should usually make classify(inv) == sRGBish true, but there are a
  // couple situations where we might still fail here, like non-finite
  // parameter values.
  if (!IsSRGBish(inv)) {
    return false;
  }

  // Now in principle we're done.
  // But to preserve the valuable invariant inv(src(1.0f)) == 1.0f, we'll tweak
  // e or f of the inverse, depending on which segment contains src(1.0f).
  float s = SkcmsTransferFunctionEval(src, 1.0f);
  if (!isfinitef_(s)) {
    return false;
  }

  float sign = s < 0 ? -1.0f : 1.0f;
  s *= sign;
  if (s < inv.d) {
    inv.f = 1.0f - sign * inv.c * s;
  } else {
    inv.e = 1.0f - sign * powf_(inv.a * s + inv.b, inv.g);
  }

  dst = inv;
  return IsSRGBish(dst);
}

bool SkcmsMatrix3x3Invert(const Matrix3x3& src, Matrix3x3& dst) {
  double a00 = src.vals[0][0], a01 = src.vals[1][0], a02 = src.vals[2][0],
         a10 = src.vals[0][1], a11 = src.vals[1][1], a12 = src.vals[2][1],
         a20 = src.vals[0][2], a21 = src.vals[1][2], a22 = src.vals[2][2];

  double b0 = a00 * a11 - a01 * a10, b1 = a00 * a12 - a02 * a10,
         b2 = a01 * a12 - a02 * a11, b3 = a20, b4 = a21, b5 = a22;

  double determinant = b0 * b5 - b1 * b4 + b2 * b3;

  if (determinant == 0) {
    return false;
  }

  double invdet = 1.0 / determinant;
  if (invdet > +FLT_MAX || invdet < -FLT_MAX ||
      !isfinitef_(static_cast<float>(invdet))) {
    return false;
  }

  b0 *= invdet;
  b1 *= invdet;
  b2 *= invdet;
  b3 *= invdet;
  b4 *= invdet;
  b5 *= invdet;

  dst.vals[0][0] = static_cast<float>(a11 * b5 - a12 * b4);
  dst.vals[1][0] = static_cast<float>(a02 * b4 - a01 * b5);
  dst.vals[2][0] = static_cast<float>(+b2);
  dst.vals[0][1] = static_cast<float>(a12 * b3 - a10 * b5);
  dst.vals[1][1] = static_cast<float>(a00 * b5 - a02 * b3);
  dst.vals[2][1] = static_cast<float>(-b1);
  dst.vals[0][2] = static_cast<float>(a10 * b4 - a11 * b3);
  dst.vals[1][2] = static_cast<float>(a01 * b3 - a00 * b4);
  dst.vals[2][2] = static_cast<float>(+b0);

  for (size_t r = 0; r < 3; ++r) {
    for (size_t c = 0; c < 3; ++c) {
      if (!isfinitef_(dst.vals[r][c])) {
        return false;
      }
    }
  }
  return true;
}

Matrix3x3 SkcmsMatrix3x3Concat(const Matrix3x3& a, const Matrix3x3& b) {
  Matrix3x3 m = {{{{0, 0, 0}, {0, 0, 0}, {0, 0, 0}}}};
  for (size_t r = 0; r < 3; r++) {
    for (size_t c = 0; c < 3; c++) {
      m.vals[r][c] = a.vals[r][0] * b.vals[0][c] + a.vals[r][1] * b.vals[1][c] +
                     a.vals[r][2] * b.vals[2][c];
    }
  }
  return m;
}

bool SkcmsAdaptToXYZD50(float wx, float wy, Matrix3x3& to_xyz_d50) {
  if (!is_zero_to_one(wx) || !is_zero_to_one(wy)) {
    return false;
  }

  // Assumes that Y is 1.0f.
  Vector3 w_xyz = {{wx / wy, 1, (1 - wx - wy) / wy}};

  // Now convert toXYZ matrix to toXYZD50.
  Vector3 w_xyz_d50 = {{0.96422f, 1.0f, 0.82521f}};

  // Calculate the chromatic adaptation matrix.  We will use the Bradford
  // method, thus the matrices below.  The Bradford method is used by Adobe and
  // is widely considered to be the best.
  Matrix3x3 xyz_to_lms = {{{
      {0.8951f, 0.2664f, -0.1614f},
      {-0.7502f, 1.7135f, 0.0367f},
      {0.0389f, -0.0685f, 1.0296f},
  }}};
  Matrix3x3 lms_to_xyz = {{{
      {0.9869929f, -0.1470543f, 0.1599627f},
      {0.4323053f, 0.5183603f, 0.0492912f},
      {-0.0085287f, 0.0400428f, 0.9684867f},
  }}};

  Vector3 src_cone = mv_mul(xyz_to_lms, w_xyz);
  Vector3 dst_cone = mv_mul(xyz_to_lms, w_xyz_d50);

  to_xyz_d50 = {{{
      {dst_cone.vals[0] / src_cone.vals[0], 0, 0},
      {0, dst_cone.vals[1] / src_cone.vals[1], 0},
      {0, 0, dst_cone.vals[2] / src_cone.vals[2]},
  }}};
  to_xyz_d50 = SkcmsMatrix3x3Concat(to_xyz_d50, xyz_to_lms);
  to_xyz_d50 = SkcmsMatrix3x3Concat(lms_to_xyz, to_xyz_d50);

  return true;
}

bool SkcmsPrimariesToXYZD50(float rx,
                            float ry,
                            float gx,
                            float gy,
                            float bx,
                            float by,
                            float wx,
                            float wy,
                            Matrix3x3& to_xyz_d50) {
  if (!is_zero_to_one(rx) || !is_zero_to_one(ry) || !is_zero_to_one(gx) ||
      !is_zero_to_one(gy) || !is_zero_to_one(bx) || !is_zero_to_one(by) ||
      !is_zero_to_one(wx) || !is_zero_to_one(wy)) {
    return false;
  }

  // First, we need to convert xy values (primaries) to XYZ.
  Matrix3x3 primaries = {{{
      {rx, gx, bx},
      {ry, gy, by},
      {1 - rx - ry, 1 - gx - gy, 1 - bx - by},
  }}};
  Matrix3x3 primaries_inv;
  if (!SkcmsMatrix3x3Invert(primaries, primaries_inv)) {
    return false;
  }

  // Assumes that Y is 1.0f.
  Vector3 w_xyz = {{wx / wy, 1, (1 - wx - wy) / wy}};
  Vector3 xyz = mv_mul(primaries_inv, w_xyz);

  Matrix3x3 to_xyz = {{{
      {xyz.vals[0], 0, 0},
      {0, xyz.vals[1], 0},
      {0, 0, xyz.vals[2]},
  }}};
  to_xyz = SkcmsMatrix3x3Concat(primaries, to_xyz);

  Matrix3x3 dx_to_d50;
  if (!SkcmsAdaptToXYZD50(wx, wy, dx_to_d50)) {
    return false;
  }

  to_xyz_d50 = SkcmsMatrix3x3Concat(dx_to_d50, to_xyz);
  return true;
}

Vector3 Matrix3x3Apply(const Matrix3x3& m, const Vector3& v) {
  return Vector3{{
      m.vals[0][0] * v.vals[0] + m.vals[0][1] * v.vals[1] +
          m.vals[0][2] * v.vals[2],
      m.vals[1][0] * v.vals[0] + m.vals[1][1] * v.vals[1] +
          m.vals[1][2] * v.vals[2],
      m.vals[2][0] * v.vals[0] + m.vals[2][1] * v.vals[1] +
          m.vals[2][2] * v.vals[2],
  }};
}

Vector3 Matrix3x3ApplyInverse(const Matrix3x3& m, const Vector3& v) {
  // Early out for the identity matrix.
  if (Equal(m, named_gamut::kXYZ)) {
    return v;
  }
  Matrix3x3 m_inv = {{{{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f, 1.f}}}};
  CHECK(SkcmsMatrix3x3Invert(m, m_inv));
  return Matrix3x3Apply(m_inv, v);
}

Vector3 TransferFunctionApply(const TransferFunction& tf, const Vector3& v) {
  return Vector3{{
      TransferFunctionEval(tf, v.vals[0]),
      TransferFunctionEval(tf, v.vals[1]),
      TransferFunctionEval(tf, v.vals[2]),
  }};
}

Vector3 TransferFunctionApplyInverse(const TransferFunction& tf,
                                     const Vector3& v) {
  // Early out for the identity transfer function.
  if (Equal(tf, named_transfer_fn::kLinear)) {
    return v;
  }
  TransferFunction tf_inv = named_transfer_fn::kLinear;
  CHECK(TransferFunctionInvert(tf, tf_inv));
  return TransferFunctionApply(tf_inv, v);
}

}  // namespace skcms

namespace named_primaries {

bool Primaries::ToXYZD50(skcms::Matrix3x3& to_xyz_d50) const {
  return skcms::SkcmsPrimariesToXYZD50(rx, ry, gx, gy, bx, by, wx, wy,
                                       to_xyz_d50);
}

}  // namespace named_primaries

namespace gfx {

namespace {

// https://en.wikipedia.org/wiki/CIELAB_color_space#Converting_between_CIELAB_and_CIEXYZ_coordinates
constexpr float kD50_x = 0.9642f;
constexpr float kD50_y = 1.0f;
constexpr float kD50_z = 0.8251f;

skcms::Matrix3x3 getXYDZ65toXYZD50matrix() {
  constexpr float kD65_x = 0.3127f;
  constexpr float kD65_y = 0.3290f;
  skcms::Matrix3x3 adapt_d65_to_d50;
  skcms::SkcmsAdaptToXYZD50(kD65_x, kD65_y, adapt_d65_to_d50);
  return adapt_d65_to_d50;
}

const skcms::Matrix3x3 kXYZD65_to_LMS = {{{
    {0.8190224432164319f, 0.3619062562801221f, -0.12887378261216414f},
    {0.0329836671980271f, 0.9292868468965546f, 0.03614466816999844f},
    {0.048177199566046255f, 0.26423952494422764f, 0.6335478258136937f},
}}};

const skcms::Matrix3x3 kOklab_to_LMS = {{{
    {0.99999999845051981432f, 0.39633779217376785678f, 0.21580375806075880339f},
    {1.0000000088817607767f, -0.1055613423236563494f,
     -0.063854174771705903402f},
    {1.0000000546724109177f, -0.089484182094965759684f,
     -1.2914855378640917399f},
}}};

std::tuple<float, float, float> ToTuple(const skcms::Vector3& v) {
  return std::make_tuple(v.vals[0], v.vals[1], v.vals[2]);
}

float PowExt(float x, float p) {
  return x < 0 ? -powf(-x, p) : powf(x, p);
}

// The hue alone of SRGBToHSL(), as it is where the saturation is not negative.
float SRGBToHue(float r, float g, float b) {
  auto [min, max] = std::minmax({r, g, b});
  float hue = 0.0f;
  float d = max - min;

  if (d != 0) {
    if (max == r) {
      hue = (g - b) / d + (g < b ? 6 : 0);
    } else if (max == g) {
      hue = (b - r) / d + 2;
    } else {
      hue = (r - g) / d + 4;
    }
    hue *= 60;
  }

  return hue >= 360 ? hue - 360 : hue;
}

}  // namespace

std::tuple<float, float, float> LabToXYZD50(float l, float a, float b) {
  float y = (l + 16.0f) / 116.0f;
  float x = y + a / 500.0f;
  float z = y - b / 200.0f;

  auto LabInverseTransferFunction = [](float t) {
    constexpr float delta = (24.0f / 116.0f);

    if (t <= delta) {
      return (108.0f / 841.0f) * (t - (16.0f / 116.0f));
    }

    return t * t * t;
  };

  x = LabInverseTransferFunction(x) * kD50_x;
  y = LabInverseTransferFunction(y) * kD50_y;
  z = LabInverseTransferFunction(z) * kD50_z;

  return std::make_tuple(x, y, z);
}

std::tuple<float, float, float> XYZD50ToLab(float x, float y, float z) {
  auto LabTransferFunction = [](float t) {
    constexpr float delta_limit =
        (24.0f / 116.0f) * (24.0f / 116.0f) * (24.0f / 116.0f);

    if (t <= delta_limit) {
      return (841.0f / 108.0f) * t + (16.0f / 116.0f);
    }
    return std::pow(t, 1.0f / 3.0f);
  };

  x = LabTransferFunction(x / kD50_x);
  y = LabTransferFunction(y / kD50_y);
  z = LabTransferFunction(z / kD50_z);

  float l = 116.0f * y - 16.0f;
  float a = 500.0f * (x - y);
  float b = 200.0f * (y - z);

  return std::make_tuple(l, a, b);
}

std::tuple<float, float, float> OklabToXYZD50(float l, float a, float b) {
  // See definition of Oklab space at.
  // https://bottosson.github.io/posts/oklab/
  const skcms::Vector3 lab_input{{l, a, b}};
  const auto lms = skcms::Matrix3x3Apply(kOklab_to_LMS, lab_input);
  const skcms::Vector3 lms_cubed{{
      lms.vals[0] * lms.vals[0] * lms.vals[0],
      lms.vals[1] * lms.vals[1] * lms.vals[1],
      lms.vals[2] * lms.vals[2] * lms.vals[2],
  }};
  const auto xyz_d65 = skcms::Matrix3x3ApplyInverse(kXYZD65_to_LMS, lms_cubed);
  // Oklab's LMS matrix is defined with respect to D65 primaries, and needs
  // chromatic adaptation to D50.
  const auto xyz = skcms::Matrix3x3Apply(getXYDZ65toXYZD50matrix(), xyz_d65);
  return std::make_tuple(xyz.vals[0], xyz.vals[1], xyz.vals[2]);
}

std::tuple<float, float, float> XYZD50ToOklab(float x, float y, float z) {
  const skcms::Vector3 xyz{{x, y, z}};
  const auto xyz_d65 =
      skcms::Matrix3x3ApplyInverse(getXYDZ65toXYZD50matrix(), xyz);
  const auto lms_cubed = skcms::Matrix3x3Apply(kXYZD65_to_LMS, xyz_d65);
  const skcms::Vector3 lms{{
      PowExt(lms_cubed.vals[0], 1.0f / 3.0f),
      PowExt(lms_cubed.vals[1], 1.0f / 3.0f),
      PowExt(lms_cubed.vals[2], 1.0f / 3.0f),
  }};
  return ToTuple(skcms::Matrix3x3ApplyInverse(kOklab_to_LMS, lms));
}

std::tuple<float, float, float> LchToLab(float l, float c, float h) {
  return std::make_tuple(l, c * std::cos(base::DegToRad(h)),
                         c * std::sin(base::DegToRad(h)));
}

std::tuple<float, float, float> LabToLch(float l, float a, float b) {
  return std::make_tuple(l, std::sqrt(a * a + b * b),
                         base::RadToDeg(atan2f(b, a)));
}

std::tuple<float, float, float> SRGBToSRGBLegacy(float r, float g, float b) {
  return std::make_tuple(r * 255.0, g * 255.0, b * 255.0);
}

std::tuple<float, float, float> SRGBLegacyToSRGB(float r, float g, float b) {
  return std::make_tuple(r / 255.0, g / 255.0, b / 255.0);
}

std::tuple<float, float, float> XYZD50ToSRGB(float x, float y, float z) {
  skcms::Vector3 c{{x, y, z}};
  c = skcms::Matrix3x3ApplyInverse(named_gamut::kSRGB, c);
  c = skcms::TransferFunctionApplyInverse(named_transfer_fn::kSRGB, c);
  return ToTuple(c);
}

std::tuple<float, float, float> SRGBToXYZD50(float r, float g, float b) {
  skcms::Vector3 c{{r, g, b}};
  c = skcms::TransferFunctionApply(named_transfer_fn::kSRGB, c);
  c = skcms::Matrix3x3Apply(named_gamut::kSRGB, c);
  return ToTuple(c);
}

std::tuple<float, float, float> HSLToSRGB(float h, float s, float l) {
  // See https://www.w3.org/TR/css-color-4/#hsl-to-rgb
  if (!s) {
    return std::make_tuple(l, l, l);
  }

  auto f = [&h, &l, &s](float n) {
    float k = fmod(n + h / 30.0f, 12.0);
    float a = s * std::min(l, 1.0f - l);
    return l - a * std::max(-1.0f, std::min({k - 3.0f, 9.0f - k, 1.0f}));
  };

  return std::make_tuple(f(0), f(8), f(4));
}

std::tuple<float, float, float> SRGBToHSL(float r, float g, float b) {
  // See https://drafts.csswg.org/css-color-4/#rgb-to-hsl
  auto [min, max] = std::minmax({r, g, b});
  float hue = 0.0f;
  float saturation = 0.0f;
  float lightness = std::midpoint(min, max);
  float d = max - min;

  if (d != 0.0f) {
    saturation = (lightness == 0.0f || lightness == 1.0f)
                     ? 0.0f
                     : (max - lightness) / std::min(lightness, 1 - lightness);
    if (max == r) {
      hue = (g - b) / d + (g < b ? 6.0f : 0.0f);
    } else if (max == g) {
      hue = (b - r) / d + 2.0f;
    } else {
      hue = (r - g) / d + 4.0f;
    }
    hue *= 60.0f;
  }

  // Very out of gamut colors can produce negative saturation.
  // If so, just rotate the hue by 180 and use a positive saturation.
  // See https://github.com/w3c/csswg-drafts/issues/9222
  if (saturation < 0) {
    hue += 180;
    saturation = std::abs(saturation);
  }

  if (hue >= 360) {
    hue -= 360;
  }

  return std::make_tuple(hue, saturation, lightness);
}

std::tuple<float, float, float> HWBToSRGB(float h, float w, float b) {
  if (w + b >= 1.0f) {
    float gray = (w / (w + b));
    return std::make_tuple(gray, gray, gray);
  }

  // Leverage HSL to RGB conversion to find HWB to RGB, see
  // https://drafts.csswg.org/css-color-4/#hwb-to-rgb
  auto [red, green, blue] = HSLToSRGB(h, 1.0f, 0.5f);

  red += w - (w + b) * red;
  green += w - (w + b) * green;
  blue += w - (w + b) * blue;

  return std::make_tuple(red, green, blue);
}

std::tuple<float, float, float> SRGBToHWB(float r, float g, float b) {
  // See https://drafts.csswg.org/css-color-4/#rgb-to-hwb
  float hue = SRGBToHue(r, g, b);
  float white = std::min({r, g, b});
  float black = 1.0f - std::max({r, g, b});

  return std::make_tuple(hue, white, black);
}

}  // namespace gfx

}  // namespace mitto
