// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Links the libraries of //mitto/libraries and calls each one, so that every
// Host's build shows that the source export holds all that their users need.
//
//   libraries_test
//
// It prints each check that fails, and then exits with an error.

#include <stdio.h>

#include <string>

#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkPathMeasure.h"
#include "third_party/skia/include/core/SkStrokeRec.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/transform.h"

namespace {

int g_failures = 0;

void Expect(bool ok, const std::string& what) {
  if (!ok) {
    printf("failed: %s\n", what.c_str());
    ++g_failures;
  }
}

void TestPaths() {
  // A shape like a D, whose round side is one curve.
  const SkPath shape = SkPathBuilder()
                           .moveTo(0, 0)
                           .cubicTo(20, 0, 20, 20, 0, 20)
                           .close()
                           .detach();
  Expect(shape.contains({10, 10}), "a point inside a curve");
  Expect(!shape.contains({16, 10}), "a point outside a curve");
  Expect(!shape.contains({10, 1}), "a point above a curve");

  const SkPath line = SkPathBuilder().moveTo(0, 0).lineTo(30, 40).detach();
  Expect(SkPathMeasure(line, false).getLength() == 50, "a line's length");

  SkStrokeRec stroke(SkStrokeRec::kFill_InitStyle);
  stroke.setStrokeStyle(4);
  SkPathBuilder outline;
  Expect(stroke.applyToPath(&outline, line), "a line's outline");
  const SkPath outlined = outline.detach();
  Expect(outlined.contains({15, 20}), "a point on a stroke");
  Expect(!outlined.contains({20, 20}), "a point beside a stroke");
}

void TestTransforms() {
  gfx::Transform transform;
  transform.Translate(10, 0);
  transform.Rotate(90);
  const gfx::PointF point = transform.MapPoint(gfx::PointF(5, 0));
  Expect(point.x() == 10 && point.y() == 5, "a transform's point");
  Expect(transform.GetCheckedInverse().MapPoint(point) == gfx::PointF(5, 0),
         "a transform's inverse");
}

}  // namespace

int main() {
  TestPaths();
  TestTransforms();
  if (g_failures == 0) {
    printf("every library links and answers\n");
  }
  return g_failures == 0 ? 0 : 1;
}
