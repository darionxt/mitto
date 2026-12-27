// Copyright (C) 2007, 2008, 2009, 2010 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_media.cc
// Upstream: third_party/blink/renderer/core/layout/layout_video.cc

#include "mitto/layout/layout_media.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/html_media_element.h"
#include "mitto/dom/html_video_element.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

LayoutMedia::LayoutMedia(HTMLMediaElement* element) : LayoutImage(element) {
  SetImageResource(bindings::MakeGarbageCollected<LayoutImageResource>());
}

const char* LayoutMedia::GetName() const {
  return "LayoutMedia";
}

bool LayoutMedia::IsImage() const {
  return false;
}

LayoutVideo::LayoutVideo(HTMLVideoElement* element) : LayoutMedia(element) {}

const char* LayoutVideo::GetName() const {
  return "LayoutVideo";
}

bool LayoutVideo::IsVideo() const {
  return true;
}

void LayoutVideo::NaturalSizeChanged() {
  // Blink asks whether the poster still shows, which it always does here.
  LayoutMedia::NaturalSizeChanged();
  UpdateNaturalSize();
}

void LayoutVideo::UpdateNaturalSize() {
  const PhysicalNaturalSizingInfo sizing_info = GetNaturalDimensions();
  if (sizing_info == natural_dimensions_) {
    return;
  }
  natural_dimensions_ = sizing_info;

  SetIntrinsicLogicalWidthsDirty();
  SetNeedsLayout();
}

PhysicalNaturalSizingInfo LayoutVideo::GetNaturalDimensions() const {
  // With no film, the poster is what shows, if there is one and it hasn't
  // failed, as one has whose URL doesn't parse. Until it loads, its size is 0
  // by 0.
  if (VideoElement().PosterImageURL().is_valid() &&
      !ImageResource()->ErrorOccurred()) {
    return LayoutMedia::GetNaturalDimensions();
  }
  return PhysicalNaturalSizingInfo::None();
}

void LayoutVideo::ImageChanged() {
  LayoutMedia::ImageChanged();
  UpdateNaturalSize();
}

bool LayoutVideo::IsReplacedNormalFlowStackingContext() const {
  return Style().GetPosition() == EPosition::kStatic &&
         VideoElement().FindAttribute(u"controls");
}

const HTMLVideoElement& LayoutVideo::VideoElement() const {
  return static_cast<const HTMLVideoElement&>(*GetElement());
}

}  // namespace mitto
