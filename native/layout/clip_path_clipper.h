// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What `clip-path` leaves of a box for a hit test: the inside of a basic shape
// in its reference box, that box with the round corners of the box, or what is
// in the shapes and texts of a <clipPath>.
//
// Upstream: third_party/blink/renderer/core/paint/clip_path_clipper.h
// Upstream: third_party/blink/renderer/core/paint/clip_path_clipper.cc

#ifndef MITTO_LAYOUT_CLIP_PATH_CLIPPER_H_
#define MITTO_LAYOUT_CLIP_PATH_CLIPPER_H_

#include <optional>

#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class HitTestLocation;
class LayoutObject;

// ClipPathClipper::LocalClipPathBoundingBox(): the bounds, in the coordinates
// of `object`, of the clip-path that its style has, or nullopt if that cuts
// nothing: there is none, `object` is a text or has no layer of its own, or the
// url() refers to no <clipPath>.
std::optional<gfx::RectF> LocalClipPathBoundingBox(const LayoutObject& object);

// ClipPathClipper::HitTest(): whether `location`, in the coordinates of
// `object`, is inside the clip-path that its style has.
bool HitTestClipPath(const LayoutObject& object,
                     const HitTestLocation& location);

// The bounds of the <clipPath> that the clip-path of `object`, a box in an svg,
// refers to, in the coordinates of the box. nullopt if it refers to none.
std::optional<gfx::RectF> ClipperBounds(const LayoutObject& object);

}  // namespace mitto

#endif  // MITTO_LAYOUT_CLIP_PATH_CLIPPER_H_
