// Copyright (C) 2007, 2008, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2007, 2009, 2010 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_media.h
// Upstream: third_party/blink/renderer/core/layout/layout_video.h

#ifndef MITTO_LAYOUT_LAYOUT_MEDIA_H_
#define MITTO_LAYOUT_LAYOUT_MEDIA_H_

#include "mitto/layout/layout_image.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/natural_sizing_info.h"

namespace mitto {

class HTMLMediaElement;
class HTMLVideoElement;

// The box of an <audio>. Blink lays the controls out in it, whose tree the
// element does not have yet.
class LayoutMedia : public LayoutImage {
 public:
  explicit LayoutMedia(HTMLMediaElement* element);

  const char* GetName() const override;
  bool IsImage() const final;
};

// The box of a <video>, whose natural size is its poster's, for as long as it
// shows that, and then its film's in Blink. No film loads here, so one without
// a poster has no natural size, as one whose film has none yet.
class LayoutVideo final : public LayoutMedia {
 public:
  explicit LayoutVideo(HTMLVideoElement* element);

  const char* GetName() const override;
  bool IsVideo() const override;

  // The element calls it too as it gets the box, as Blink's
  // UpdateFromElement() does.
  void UpdateNaturalSize();

  PhysicalNaturalSizingInfo GetNaturalDimensions() const override;
  void NaturalSizeChanged() override;
  void ImageChanged() override;
  // One with controls.
  bool IsReplacedNormalFlowStackingContext() const override;

 private:
  const HTMLVideoElement& VideoElement() const;
};

template <>
struct DowncastTraits<LayoutVideo> {
  static bool AllowFrom(const LayoutObject& object) { return object.IsVideo(); }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_MEDIA_H_
