// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What `clip-path` leaves of a box for a hit test: the inside of a basic shape
// in its reference box, or that box with the round corners of the box. A
// reference to a <clipPath> leaves everything, as nothing follows it yet.
//
// Upstream: third_party/blink/renderer/core/paint/clip_path_clipper.h
// Upstream: third_party/blink/renderer/core/paint/clip_path_clipper.cc

#ifndef MITTO_LAYOUT_CLIP_PATH_CLIPPER_H_
#define MITTO_LAYOUT_CLIP_PATH_CLIPPER_H_

namespace mitto {

class HitTestLocation;
class LayoutBoxModelObject;

// ClipPathClipper::HitTest(): whether `location`, in the coordinates of
// `object`, is inside the clip-path that its style has.
bool HitTestClipPath(const LayoutBoxModelObject& object,
                     const HitTestLocation& location);

}  // namespace mitto

#endif  // MITTO_LAYOUT_CLIP_PATH_CLIPPER_H_
