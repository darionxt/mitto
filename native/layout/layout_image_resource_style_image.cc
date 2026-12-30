// Copyright (C) 1999 Lars Knoll <knoll@kde.org>
// Copyright (C) 1999 Antti Koivisto <koivisto@kde.org>
// Copyright (C) 2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2006 Allan Sandfeld Jensen <kde@carewolf.com>
// Copyright (C) 2006 Samuel Weinig <sam.weinig@gmail.com>
// Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2010 Patrick Gansterer <paroga@paroga.com>
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2021 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/resolver/element_style_resources.cc
// Upstream: third_party/blink/renderer/core/layout/layout_image_resource_style_image.cc
// Upstream: third_party/blink/renderer/core/style/style_crossfade_image.cc
// Upstream: third_party/blink/renderer/core/style/style_fetched_image.cc
// Upstream: third_party/blink/renderer/core/style/style_generated_image.cc
// Upstream: third_party/blink/renderer/core/style/style_image.cc
// Upstream: third_party/blink/renderer/core/style/style_image_set.cc

#include "mitto/layout/layout_image_resource_style_image.h"

#include <optional>
#include <utility>

#include "base/auto_reset.h"
#include "base/check.h"
#include "mitto/css/css_image_values.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/document.h"
#include "mitto/dom/image_header.h"
#include "mitto/dom/style_images.h"
#include "mitto/dom/style_version.h"
#include "mitto/layout/layout_image.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

bool CanRender(const StyleImages& images, const CssValue& value) {
  if (const auto* const url = DynamicTo<CssUriValue>(&value)) {
    const Resource* const resource = images.ResourceOf(*url);
    return resource && resource->HasImage() && !resource->ErrorOccurred();
  }
  if (const auto* const set = DynamicTo<CssImageSetValue>(&value)) {
    const CssImageSetValue::Option* const best = images.BestOptionOf(*set);
    return best && CanRender(images, *best->image);
  }
  if (const auto* const pair = DynamicTo<CssCrossfadeValue>(&value)) {
    return CanRender(images, pair->FromImage()) &&
           CanRender(images, pair->ToImage());
  }
  // One that nothing loads for, or the `none` of a cross-fade.
  return true;
}

bool HasFailed(const StyleImages& images, const CssValue& value) {
  if (const auto* const url = DynamicTo<CssUriValue>(&value)) {
    // A null one was blocked before there was a request.
    const Resource* const resource = images.ResourceOf(*url);
    return images.HasAskedFor(*url) && (!resource || resource->ErrorOccurred());
  }
  if (const auto* const set = DynamicTo<CssImageSetValue>(&value)) {
    const CssImageSetValue::Option* const best = images.BestOptionOf(*set);
    return best && HasFailed(images, *best->image);
  }
  if (const auto* const pair = DynamicTo<CssCrossfadeValue>(&value)) {
    return HasFailed(images, pair->FromImage()) ||
           HasFailed(images, pair->ToImage());
  }
  return false;
}

NaturalSizingInfo SizingInfoOf(const StyleImages& images,
                               const CssValue& value,
                               float multiplier,
                               RespectImageOrientationEnum orientation);

// Whether a cross-fade has no image of `value`: of `none`, and of a paint(),
// which StyleImageLoader::CrossfadeArgument() leaves out.
bool IsNoImageOfCrossfade(const CssValue& value) {
  return value.type() == CssValue::Type::kIdentifier ||
         CssPaintValue::Is(value);
}

// StyleFetchedImage. `resolution` is what an image-set() gives it, or 0.
NaturalSizingInfo SizingInfoOfUrl(const StyleImages& images,
                                  const CssUriValue& url,
                                  double resolution,
                                  float multiplier,
                                  RespectImageOrientationEnum orientation) {
  const Resource* const resource = images.ResourceOf(url);
  if (!resource || !resource->HasImage()) {
    return NaturalSizingInfo::MakeFixed(gfx::SizeF());
  }
  const ImageHeader& image = *resource->Image();
  if (image.kind == ImageHeader::Kind::kBitmap && resolution > 0) {
    multiplier /= static_cast<float>(resolution);
  }
  return NaturalDimensionsOf(
      image,
      resource->IsCorsSameOrigin() ? orientation : kRespectImageOrientation,
      multiplier);
}

// https://drafts.csswg.org/css-images-4/#cross-fade-sizing
NaturalSizingInfo SizingInfoOfCrossfade(const StyleImages& images,
                                        const CssCrossfadeValue& pair,
                                        float multiplier) {
  if (IsNoImageOfCrossfade(pair.FromImage()) ||
      IsNoImageOfCrossfade(pair.ToImage())) {
    return NaturalSizingInfo::None();
  }
  const NaturalSizingInfo from = SizingInfoOf(
      images, pair.FromImage(), multiplier, kRespectImageOrientation);
  const NaturalSizingInfo to = SizingInfoOf(images, pair.ToImage(), multiplier,
                                            kRespectImageOrientation);
  if (from == to) {
    return from;
  }
  // The weights add up to 1, as one image has what the other leaves.
  const CssPrimitiveValue& percentage = pair.Percentage();
  double share = percentage.GetValueIfKnown().value_or(0);
  if (percentage.IsPercentage()) {
    share /= 100;
  }
  const float given = static_cast<float>(share);
  const float rest = 1 - given;
  const bool is_of_first =
      pair.syntax() == CssCrossfadeValue::Syntax::kStandard;
  const float from_weight = is_of_first ? given : rest;
  const float to_weight = is_of_first ? rest : given;
  NaturalSizingInfo sizing_info = NaturalSizingInfo::None();
  sizing_info.size = gfx::SizeF(
      from.size.width() * from_weight + to.size.width() * to_weight,
      from.size.height() * from_weight + to.size.height() * to_weight);
  sizing_info.has_width = from.has_width || to.has_width;
  sizing_info.has_height = from.has_height || to.has_height;
  if (sizing_info.has_width && sizing_info.has_height) {
    sizing_info.aspect_ratio = sizing_info.size;
  }
  return sizing_info;
}

// StyleImage::GetNaturalSizingInfo().
NaturalSizingInfo SizingInfoOf(const StyleImages& images,
                               const CssValue& value,
                               float multiplier,
                               RespectImageOrientationEnum orientation) {
  if (const auto* const url = DynamicTo<CssUriValue>(&value)) {
    return SizingInfoOfUrl(images, *url, /*resolution=*/0, multiplier,
                           orientation);
  }
  if (const auto* const set = DynamicTo<CssImageSetValue>(&value)) {
    const CssImageSetValue::Option* const best = images.BestOptionOf(*set);
    if (!best) {
      return NaturalSizingInfo::None();
    }
    if (const auto* const url = DynamicTo<CssUriValue>(best->image.get())) {
      return SizingInfoOfUrl(images, *url, StyleImages::ResolutionOf(*best),
                             multiplier, orientation);
    }
    return SizingInfoOf(images, *best->image, multiplier, orientation);
  }
  if (const auto* const pair = DynamicTo<CssCrossfadeValue>(&value)) {
    return SizingInfoOfCrossfade(images, *pair, multiplier);
  }
  // StyleGeneratedImage: a gradient, a color and paint().
  return NaturalSizingInfo::None();
}

}  // namespace

LayoutImageResourceStyleImage::LayoutImageResourceStyleImage(
    scoped_refptr<const StyleImage> style_image,
    bool is_observed)
    : style_image_(std::move(style_image)),
      hears_of_present_images_(!is_observed) {
  DCHECK(style_image_);
}

LayoutImageResourceStyleImage::~LayoutImageResourceStyleImage() = default;

void LayoutImageResourceStyleImage::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(resources_);
  LayoutImageResource::Trace(visitor);
}

void LayoutImageResourceStyleImage::Initialize(LayoutObject* layout_object) {
  LayoutImageResource::Initialize(layout_object);

  crossfade_ = DynamicTo<CssCrossfadeValue>(&style_image_->Value());
  if (!crossfade_) {
    hears_of_present_images_ = true;
  } else if (!GetStyleImages().AddClient(*crossfade_)) {
    hears_of_present_images_ = false;
  }
  if (!AddResourcesOf(style_image_->Value())) {
    GetStyleImages().AddWaiting(*this);
  } else if (layout_object->HasStyle() && HearsOfImage()) {
    // A box without a style looks at the size once it gets one.
    TellBox();
  }
}

void LayoutImageResourceStyleImage::Shutdown() {
  GetStyleImages().RemoveWaiting(*this);
  RemoveResources();
  if (crossfade_) {
    GetStyleImages().RemoveClient(*crossfade_);
    crossfade_ = nullptr;
  }
}

void LayoutImageResourceStyleImage::DidLoadStyleImages() {
  RemoveResources();
  AddResourcesOf(style_image_->Value());
  if (ErrorOccurred()) {
    GetLayoutImage().GeneratedImageFailed(/*is_at_once=*/true);
  } else if (hears_of_present_images_) {
    GetLayoutImage().ImageChanged();
  }
}

void LayoutImageResourceStyleImage::TellBox() {
  if (ErrorOccurred()) {
    GetLayoutImage().GeneratedImageFailed(/*is_at_once=*/false);
  } else {
    GetLayoutImage().ImageChanged();
  }
}

bool LayoutImageResourceStyleImage::AddResourcesOf(const CssValue& value) {
  StyleImages& images = GetStyleImages();
  if (const auto* const url = DynamicTo<CssUriValue>(&value)) {
    if (Resource* const resource = images.ResourceOf(*url)) {
      const base::AutoReset<bool> adding(&is_adding_, true);
      resources_.push_back(resource);
      resource->AddClient(this);
    }
    return images.HasAskedFor(*url);
  }
  if (const auto* const set = DynamicTo<CssImageSetValue>(&value)) {
    const CssImageSetValue::Option* const best = images.BestOptionOf(*set);
    return !best || AddResourcesOf(*best->image);
  }
  if (const auto* const pair = DynamicTo<CssCrossfadeValue>(&value)) {
    const bool has_from = AddResourcesOf(pair->FromImage());
    return AddResourcesOf(pair->ToImage()) && has_from;
  }
  return true;
}

void LayoutImageResourceStyleImage::RemoveResources() {
  for (size_t i = 0; i < resources_.size(); ++i) {
    resources_[i]->RemoveClient(this);
  }
  resources_.clear();
}

bool LayoutImageResourceStyleImage::HasImage() const {
  return true;
}

bool LayoutImageResourceStyleImage::IsSizeAvailable() const {
  return CanRender(GetStyleImages(), style_image_->Value());
}

bool LayoutImageResourceStyleImage::ErrorOccurred() const {
  return HasFailed(GetStyleImages(), style_image_->Value());
}

bool LayoutImageResourceStyleImage::HearsOfImage() const {
  return resources_.size() > 0 && hears_of_present_images_;
}

NaturalSizingInfo LayoutImageResourceStyleImage::GetNaturalDimensions(
    float multiplier) const {
  return SizingInfoOf(GetStyleImages(), style_image_->Value(), multiplier,
                      ImageOrientation());
}

RespectImageOrientationEnum LayoutImageResourceStyleImage::ImageOrientation()
    const {
  // That of an opaque origin image is respected where its size is read.
  return GetLayoutImage().Style().ImageOrientation();
}

void LayoutImageResourceStyleImage::NotifyFinished(Resource& resource) {
  if (is_adding_) {
    return;
  }
  TellBox();
  RunStyleChangeCallbacks();
}

ImageVisibility LayoutImageResourceStyleImage::GetImageVisibility() const {
  // What observes the images of a cross-fade is the cross-fade, which says
  // nothing of where it is.
  return crossfade_ ? ImageVisibility::kNotVisible
                    : LayoutImageResource::GetImageVisibility();
}

LayoutImage& LayoutImageResourceStyleImage::GetLayoutImage() const {
  return To<LayoutImage>(GetLayoutObject());
}

StyleImages& LayoutImageResourceStyleImage::GetStyleImages() const {
  return GetLayoutImage().GetDocument().EnsureStyleImages();
}

bool HasStyleImageFailed(const StyleImage& image, Document& document) {
  return HasFailed(document.EnsureStyleImages(), image.Value());
}

bool CanRenderStyleImage(const StyleImage& image, const StyleImages& images) {
  return CanRender(images, image.Value());
}

NaturalSizingInfo StyleImageSizingInfo(
    const StyleImage& image,
    const StyleImages& images,
    float multiplier,
    RespectImageOrientationEnum orientation) {
  return SizingInfoOf(images, image.Value(), multiplier, orientation);
}

}  // namespace mitto
