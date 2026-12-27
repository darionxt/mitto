// Copyright 2014 Google Inc.
// Use of this source code is governed by a BSD-style license that can be
// found in the file third_party/skia/LICENSE of Chromium's source tree.
//
// The dashes of a stroked path, as Skia's dash path effect cuts them. The paths
// that mitto links (//mitto/skia:path) are without Skia's path effects, whose
// base class brings its painting. Nothing here culls the dashes to an area, as
// only painting does.
//
// Upstream: third_party/skia/src/utils/SkDashPathPriv.h
// Upstream: third_party/skia/src/utils/SkDashPath.cpp

#ifndef MITTO_GEOMETRY_DASH_PATH_H_
#define MITTO_GEOMETRY_DASH_PATH_H_

#include "base/containers/span.h"

class SkPath;
class SkPathBuilder;
class SkStrokeRec;

namespace mitto {

// Puts the dashes of `path` into `dashes`, which is empty. `intervals` are the
// lengths of a dash, of the gap after it, of the next dash and so on, over and
// over, and the path starts `phase` into them. `stroke` is how the dashes are
// stroked after that: it fills them for a straight line, whose dashes come out
// as the areas that they cover.
//
// Returns false for a path that is stroked whole, by `stroke` as it is after
// that: with an odd number of intervals, a negative one or none above 0, or
// with too many dashes.
bool DashPath(const SkPath& path,
              base::span<const float> intervals,
              float phase,
              SkStrokeRec& stroke,
              SkPathBuilder& dashes);

}  // namespace mitto

#endif  // MITTO_GEOMETRY_DASH_PATH_H_
