// Copyright (C) 2005, 2006 Apple Computer, Inc.  All rights reserved.
//               2010 Dirk Schulze <krit@webkit.org>
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/transforms/affine_transform.h
// Upstream: third_party/blink/renderer/platform/transforms/affine_transform.cc

#ifndef MITTO_GEOMETRY_AFFINE_TRANSFORM_H_
#define MITTO_GEOMETRY_AFFINE_TRANSFORM_H_

#include <array>

namespace gfx {
class PointF;
class QuadF;
class RectF;
class Transform;
}  // namespace gfx

namespace mitto {

// A 2D transform of six doubles, a to f, as SVG's matrices are.
class AffineTransform {
 public:
  constexpr AffineTransform() : transform_{1, 0, 0, 1, 0, 0} {}
  constexpr AffineTransform(double a,
                            double b,
                            double c,
                            double d,
                            double e,
                            double f)
      : transform_{a, b, c, d, e, f} {}

  // Each coordinate is clamped to a float, and NaN is 0.
  [[nodiscard]] gfx::PointF MapPoint(const gfx::PointF& point) const;
  [[nodiscard]] gfx::RectF MapRect(const gfx::RectF& rect) const;
  [[nodiscard]] gfx::QuadF MapQuad(const gfx::QuadF& quad) const;

  bool IsIdentity() const { return *this == AffineTransform(); }
  bool IsIdentityOrTranslation() const {
    return A() == 1 && B() == 0 && C() == 0 && D() == 1;
  }

  double A() const { return transform_[0]; }
  void SetA(double a) { transform_[0] = a; }
  double B() const { return transform_[1]; }
  void SetB(double b) { transform_[1] = b; }
  double C() const { return transform_[2]; }
  void SetC(double c) { transform_[2] = c; }
  double D() const { return transform_[3]; }
  void SetD(double d) { transform_[3] = d; }
  double E() const { return transform_[4]; }
  void SetE(double e) { transform_[4] = e; }
  double F() const { return transform_[5]; }
  void SetF(double f) { transform_[5] = f; }

  // this' = this * other
  AffineTransform& PreConcat(const AffineTransform& other);
  // this' = other * this
  AffineTransform& PostConcat(const AffineTransform& other);

  // The semantics of the following methods are the same as PreConcat(), i.e.
  // this' = this * operation. Angles are in degrees but for RotateRadians().
  AffineTransform& Scale(double s);
  AffineTransform& Scale(double sx, double sy);
  AffineTransform& Rotate(double angle);
  AffineTransform& RotateRadians(double angle);
  AffineTransform& RotateFromVector(double x, double y);
  AffineTransform& Translate(double tx, double ty);
  AffineTransform& SkewX(double angle);
  AffineTransform& SkewY(double angle);

  double XScaleSquared() const;
  double XScale() const;
  double YScaleSquared() const;
  double YScale() const;

  double Det() const;
  bool IsInvertible() const;
  // The identity for one that is not invertible.
  [[nodiscard]] AffineTransform Inverse() const;

  // Creates an AffineTransform by extracting affine components from
  // gfx::Transform and ignoring other components.
  [[nodiscard]] static AffineTransform FromTransform(
      const gfx::Transform& transform);
  [[nodiscard]] gfx::Transform ToTransform() const;

  bool operator==(const AffineTransform&) const = default;

  // *this = *this * t (i.e., a multRight)
  AffineTransform& operator*=(const AffineTransform& t) { return PreConcat(t); }
  // result = *this * t (i.e., a multRight)
  AffineTransform operator*(const AffineTransform& t) const {
    AffineTransform result = *this;
    result *= t;
    return result;
  }

  [[nodiscard]] static constexpr AffineTransform Translation(double x,
                                                             double y) {
    return AffineTransform(1, 0, 0, 1, x, y);
  }
  [[nodiscard]] static constexpr AffineTransform MakeScale(double s) {
    return AffineTransform(s, 0, 0, s, 0, 0);
  }
  [[nodiscard]] static AffineTransform MakeRotationAroundPoint(double angle,
                                                               double cx,
                                                               double cy);

  // The 2d version of gfx::Transform::Zoom().
  AffineTransform& Zoom(double zoom_factor);

 private:
  AffineTransform& Shear(double sx, double sy);

  std::array<double, 6> transform_;
};

}  // namespace mitto

#endif  // MITTO_GEOMETRY_AFFINE_TRANSFORM_H_
