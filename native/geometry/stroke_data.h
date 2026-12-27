// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/platform/geometry/stroke_data.h
// Upstream: third_party/blink/renderer/platform/geometry/stroke_data.cc

#ifndef MITTO_GEOMETRY_STROKE_DATA_H_
#define MITTO_GEOMETRY_STROKE_DATA_H_

#include <vector>

#include "third_party/skia/include/core/SkPaint.h"

namespace mitto {

// How a path is stroked.
struct StrokeData {
  StrokeData();
  StrokeData(const StrokeData& other);
  StrokeData(StrokeData&& other);
  StrokeData& operator=(const StrokeData& other);
  StrokeData& operator=(StrokeData&& other);
  ~StrokeData();

  // The lengths of a dash, of the gap after it and so on, or none for a stroke
  // without gaps. An odd number of them is taken twice in a row.
  void SetLineDash(const std::vector<float>& lengths, float offset);

  float thickness = 0;
  SkPaint::Cap line_cap = SkPaint::kDefault_Cap;
  SkPaint::Join line_join = SkPaint::kDefault_Join;
  float miter_limit = 4;
  std::vector<float> dashes;
  float dash_offset = 0;
};

}  // namespace mitto

#endif  // MITTO_GEOMETRY_STROKE_DATA_H_
