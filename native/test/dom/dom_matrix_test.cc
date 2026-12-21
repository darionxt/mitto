// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/geometry/dom_matrix_test.cc

#include "mitto/dom/dom_matrix.h"

#include <cmath>
#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/dom_matrix_read_only.h"
#include "mitto/dom/dom_point.h"
#include "mitto/dom/dom_quad.h"
#include "mitto/dom/dom_rect.h"
#include "mitto/test/dom/dom_test_helpers.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// The matrix's 16 values in column-major order, then whether it is of the
// plane.
std::string ToText(const DOMMatrixReadOnly& matrix) {
  std::string text;
  for (const double value :
       {matrix.M11(), matrix.M12(), matrix.M13(), matrix.M14(), matrix.M21(),
        matrix.M22(), matrix.M23(), matrix.M24(), matrix.M31(), matrix.M32(),
        matrix.M33(), matrix.M34(), matrix.M41(), matrix.M42(), matrix.M43(),
        matrix.M44()}) {
    text += std::isnan(value) ? "nan" : std::to_string(value);
    text += " ";
  }
  return text + (matrix.Is2D() ? "2d" : "3d");
}

DOMMatrix* FromMatrix(const bindings::DOMMatrixInit& init) {
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  DOMMatrix* const matrix = DOMMatrix::FromMatrix(init, exception_state);
  EXPECT_FALSE(exception_state.HadException());
  return matrix;
}

}  // namespace

TEST(DOMMatrixTest, Fixup) {
  const TestIsolate isolate;
  bindings::DOMMatrixInit init;
  init.a = 1.0;
  init.b = 2.0;
  init.c = 3.0;
  init.d = 4.0;
  init.e = 5.0;
  init.f = 6.0;

  const DOMMatrix* const matrix = FromMatrix(init);

  ASSERT_TRUE(matrix);
  EXPECT_EQ(matrix->M11(), 1.0);
  EXPECT_EQ(matrix->M12(), 2.0);
  EXPECT_EQ(matrix->M21(), 3.0);
  EXPECT_EQ(matrix->M22(), 4.0);
  EXPECT_EQ(matrix->M41(), 5.0);
  EXPECT_EQ(matrix->M42(), 6.0);
  EXPECT_TRUE(matrix->Is2D());
  // The dictionary that a page gave stays as it was.
  EXPECT_FALSE(init.m_11.has_value());
}

TEST(DOMMatrixTest, FixupWithFallback) {
  const TestIsolate isolate;

  const DOMMatrix* const matrix = FromMatrix(bindings::DOMMatrixInit());

  ASSERT_TRUE(matrix);
  EXPECT_TRUE(matrix->IsIdentity());
  EXPECT_TRUE(matrix->Is2D());
}

TEST(DOMMatrixTest, TwoValuesThatAreBothNaNDoNotDiffer) {
  const TestIsolate isolate;
  bindings::DOMMatrixInit init;
  init.a = std::nan("");
  init.m_11 = std::nan("");

  const DOMMatrix* const matrix = FromMatrix(init);

  ASSERT_TRUE(matrix);
  EXPECT_TRUE(std::isnan(matrix->A()));
}

TEST(DOMMatrixTest, AValueOffThePlaneMakesA3DMatrix) {
  const TestIsolate isolate;
  bindings::DOMMatrixInit init;
  init.m_33 = 2;

  const DOMMatrix* const matrix = FromMatrix(init);

  ASSERT_TRUE(matrix);
  EXPECT_FALSE(matrix->Is2D());
  EXPECT_EQ(matrix->M33(), 2.0);
}

TEST(DOMMatrixTest, ASetterOffThePlaneLeavesItForGood) {
  const TestIsolate isolate;
  DOMMatrix* const matrix = DOMMatrix::Create();

  matrix->SetM13(0);
  EXPECT_TRUE(matrix->Is2D());
  matrix->SetM13(1);
  EXPECT_FALSE(matrix->Is2D());
  matrix->SetM13(0);
  EXPECT_FALSE(matrix->Is2D());
}

TEST(DOMMatrixTest, MissingArguments) {
  const TestIsolate isolate;

  // scale(2): scaleY is scaleX.
  const DOMMatrix* const scaled =
      DOMMatrix::Create()->ScaleSelf(2, std::nullopt, 1, 0, 0, 0);
  EXPECT_EQ(ToText(*scaled),
            ToText(*DOMMatrix::Create()->ScaleSelf(2, 2, 1, 0, 0, 0)));

  // rotate(90): about the z axis, so still of the plane.
  const DOMMatrix* const turned =
      DOMMatrix::Create()->RotateSelf(90, std::nullopt, std::nullopt);
  EXPECT_TRUE(turned->Is2D());
  EXPECT_DOUBLE_EQ(turned->B(), 1.0);

  // rotate(90, 0): about the x axis.
  const DOMMatrix* const tilted =
      DOMMatrix::Create()->RotateSelf(90, 0, std::nullopt);
  EXPECT_FALSE(tilted->Is2D());
}

TEST(DOMMatrixTest, ASingularMatrixInvertsToNaN) {
  const TestIsolate isolate;
  DOMMatrix* const matrix = DOMMatrix::Create();
  matrix->SetA(0);

  matrix->InvertSelf();

  EXPECT_TRUE(std::isnan(matrix->M11()));
  EXPECT_TRUE(std::isnan(matrix->M44()));
  EXPECT_FALSE(matrix->Is2D());
}

TEST(DOMMatrixTest, MultiplyingByA3DMatrixLeavesThePlane) {
  const TestIsolate isolate;
  DOMMatrix* const matrix = DOMMatrix::Create();
  matrix->TranslateSelf(10, 20, 0);
  DOMMatrix* const other = DOMMatrix::Create();
  other->SetM43(5);

  matrix->MultiplySelf(*other);

  EXPECT_FALSE(matrix->Is2D());
  EXPECT_EQ(matrix->M41(), 10.0);
  EXPECT_EQ(matrix->M43(), 5.0);
}

TEST(DOMMatrixTest, ToStringOfThePlaneAndOfSpace) {
  const TestIsolate isolate;
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  DOMMatrix* const matrix = DOMMatrix::Create();
  matrix->TranslateSelf(1.5, -2, 0);

  EXPECT_EQ(matrix->ToString(exception_state), u"matrix(1, 0, 0, 1, 1.5, -2)");
  matrix->SetM34(-0.25);
  EXPECT_EQ(matrix->ToString(exception_state),
            u"matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -0.25, 1.5, -2, 0, 1)");
  EXPECT_FALSE(exception_state.HadException());
}

TEST(DOMMatrixTest, TransformsAPoint) {
  const TestIsolate isolate;
  DOMMatrix* const matrix = DOMMatrix::Create();
  matrix->ScaleSelf(2, 3, 1, 0, 0, 0);
  matrix->TranslateSelf(1, 1, 0);

  const DOMPoint* const point = matrix->Transformed(1, 2, 0, 1);

  EXPECT_EQ(point->X(), 4.0);
  EXPECT_EQ(point->Y(), 9.0);
  EXPECT_EQ(point->Z(), 0.0);
  EXPECT_EQ(point->W(), 1.0);
}

TEST(DOMQuadTest, BoundsFollowItsPoints) {
  const TestIsolate isolate;
  bindings::DOMRectInit rect;
  rect.x = 1;
  rect.y = 2;
  rect.width = 3;
  rect.height = 4;
  DOMQuad* const quad = DOMQuad::FromRect(rect);

  const DOMRect* bounds = quad->GetBounds();
  EXPECT_EQ(bounds->X(), 1.0);
  EXPECT_EQ(bounds->Width(), 3.0);

  quad->P3()->SetX(10);
  bounds = quad->GetBounds();
  EXPECT_EQ(bounds->Width(), 9.0);

  quad->P1()->SetY(std::nan(""));
  EXPECT_TRUE(std::isnan(quad->GetBounds()->Y()));
}

}  // namespace mitto
