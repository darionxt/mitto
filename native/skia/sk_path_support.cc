// Copyright 2009 The Android Open Source Project
// Copyright 2006 The Android Open Source Project
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// What Skia's path code calls in files of Skia that //mitto/skia:path leaves
// out, as they bring colors, shaders and the rest of painting. The linker on
// Windows asks for every function that an object names, called or not.
//
// Upstream: third_party/skia/src/core/SkCubicClipper.cpp
// Upstream: third_party/skia/src/core/SkPaint.cpp

#include <stddef.h>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkScalar.h"
#include "third_party/skia/include/core/SkString.h"
#include "third_party/skia/src/core/SkBuffer.h"
#include "third_party/skia/src/core/SkCubicClipper.h"
#include "third_party/skia/src/core/SkStringUtils.h"

// SkPath::contains() finds with this where a curve crosses the point's line.
bool SkCubicClipper::ChopMonoAtY(const SkPoint pts[4],
                                 SkScalar y,
                                 SkScalar* t) {
  // SAFETY: the function takes a curve's four points.
  const auto points = UNSAFE_BUFFERS(base::span<const SkPoint, 4>(pts, 4u));
  const SkScalar y0 = points[0].fY - y;
  const SkScalar y1 = points[1].fY - y;
  const SkScalar y2 = points[2].fY - y;
  const SkScalar y3 = points[3].fY - y;

  // The parameters where the curve is below zero and above it.
  SkScalar negative;
  SkScalar positive;
  if (y0 < 0) {
    if (y3 < 0) {
      return false;
    }
    negative = 0;
    positive = SK_Scalar1;
  } else if (y0 > 0) {
    if (y3 > 0) {
      return false;
    }
    negative = SK_Scalar1;
    positive = 0;
  } else {
    *t = 0;
    return true;
  }

  constexpr SkScalar kTolerance = SK_Scalar1 / 65536;
  do {
    const SkScalar middle = (positive + negative) / 2;
    const SkScalar y01 = SkScalarInterp(y0, y1, middle);
    const SkScalar y12 = SkScalarInterp(y1, y2, middle);
    const SkScalar y23 = SkScalarInterp(y2, y3, middle);
    const SkScalar y012 = SkScalarInterp(y01, y12, middle);
    const SkScalar y123 = SkScalarInterp(y12, y23, middle);
    const SkScalar y0123 = SkScalarInterp(y012, y123, middle);
    if (y0123 == 0) {
      *t = middle;
      return true;
    }
    if (y0123 < 0) {
      negative = middle;
    } else {
      positive = middle;
    }
    // Not `>`, which a NaN would never leave.
  } while (!(SkScalarAbs(positive - negative) <= kTolerance));

  *t = (negative + positive) / 2;
  return true;
}

// SkStrokeRec::applyToPaint() writes a stroke into a paint with these.
void SkPaint::setStyle(Style style) {
  if (static_cast<unsigned>(style) < kStyleCount) {
    fBitfields.fStyle = style;
  }
}

void SkPaint::setStrokeWidth(SkScalar width) {
  if (width >= 0) {
    fWidth = width;
  }
}

void SkPaint::setStrokeMiter(SkScalar limit) {
  if (limit >= 0) {
    fMiterLimit = limit;
  }
}

void SkPaint::setStrokeCap(Cap cap) {
  if (static_cast<unsigned>(cap) < kCapCount) {
    fBitfields.fCapType = cap;
  }
}

void SkPaint::setStrokeJoin(Join join) {
  if (static_cast<unsigned>(join) < kJoinCount) {
    fBitfields.fJoinType = join;
  }
}

// The rest serves only Skia's dumps of a rectangle or a matrix for debugging,
// and the files that Skia writes a rounded rectangle to. mitto uses neither.
SkString::SkString() {
  NOTREACHED();
}

SkString::~SkString() {
  NOTREACHED();
}

void SkString::reset() {
  NOTREACHED();
}

void SkString::insert(size_t offset, const char text[]) {
  NOTREACHED();
}

void SkString::printf(const char format[], ...) {
  NOTREACHED();
}

void SkString::appendf(const char format[], ...) {
  NOTREACHED();
}

void SkAppendScalar(SkString* string,
                    SkScalar value,
                    SkScalarAsStringType type) {
  NOTREACHED();
}

bool SkRBuffer::read(void* buffer, size_t size) {
  NOTREACHED();
}

void SkWBuffer::writeNoSizeCheck(const void* buffer, size_t size) {
  NOTREACHED();
}
