// Copyright (C) 1999 Lars Knoll <knoll@kde.org>
// Copyright (C) 1999 Antti Koivisto <koivisto@kde.org>
// Copyright (C) 2000 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2006 Allan Sandfeld Jensen <kde@carewolf.com>
// Copyright (C) 2006 Samuel Weinig <sam.weinig@gmail.com>
// Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2010 Patrick Gansterer <paroga@paroga.com>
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
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/layout_image_resource.cc
// Upstream: third_party/blink/renderer/core/loader/resource/image_resource_content.cc

#include "mitto/layout/layout_image_resource.h"

#include "base/auto_reset.h"
#include "base/check.h"
#include "mitto/dom/style_version.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

gfx::SizeF ApplyClampedZoom(gfx::SizeF size, float multiplier) {
  // Don't let images that have a width/height >= 1 shrink below 1 when zoomed.
  const gfx::SizeF minimum_size(size.width() > 0 ? 1 : 0,
                                size.height() > 0 ? 1 : 0);
  size.Scale(multiplier);
  size.SetToMax(minimum_size);
  return size;
}

}  // namespace

LayoutImageResource::LayoutImageResource() = default;

LayoutImageResource::~LayoutImageResource() = default;

void LayoutImageResource::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(layout_object_);
  visitor->Trace(cached_image_);
  ResourceClient::Trace(visitor);
}

void LayoutImageResource::Initialize(LayoutObject* layout_object) {
  DCHECK(!layout_object_);
  DCHECK(layout_object);
  layout_object_ = layout_object;
}

void LayoutImageResource::Shutdown() {
  DCHECK(layout_object_);

  if (cached_image_) {
    cached_image_->RemoveClient(this);
  }
}

void LayoutImageResource::SetImageResource(Resource* new_image) {
  DCHECK(layout_object_);

  if (cached_image_ == new_image) {
    return;
  }

  const base::AutoReset<bool> setting_image(&is_setting_image_, true);
  if (cached_image_) {
    cached_image_->RemoveClient(this);
  }
  cached_image_ = new_image;
  if (cached_image_) {
    // One that has ended tells the box at once.
    cached_image_->AddClient(this);
  } else {
    layout_object_->ImageChanged();
  }
}

bool LayoutImageResource::HasImage() const {
  return cached_image_ != nullptr;
}

bool LayoutImageResource::IsSizeAvailable() const {
  return cached_image_ && cached_image_->HasImage();
}

bool LayoutImageResource::ErrorOccurred() const {
  return cached_image_ && cached_image_->ErrorOccurred();
}

bool LayoutImageResource::HearsOfImage() const {
  return true;
}

RespectImageOrientationEnum LayoutImageResource::ImageOrientation() const {
  DCHECK(cached_image_);
  // Always respect the orientation of opaque origin images to avoid leaking
  // image data. Otherwise pull orientation from the layout object's style.
  return cached_image_->IsCorsSameOrigin()
             ? layout_object_->Style().ImageOrientation()
             : kRespectImageOrientation;
}

NaturalSizingInfo LayoutImageResource::GetNaturalDimensions(
    float multiplier) const {
  if (!IsSizeAvailable()) {
    return NaturalSizingInfo::None();
  }
  NaturalSizingInfo sizing_info = NaturalDimensionsOf(
      *cached_image_->Image(), ImageOrientation(), multiplier);
  if (const auto* const layout_image =
          DynamicTo<LayoutImage>(*layout_object_)) {
    sizing_info.size.Scale(layout_image->ImageDevicePixelRatio());
  }
  return sizing_info;
}

void LayoutImageResource::NotifyFinished(Resource& resource) {
  if (&resource != cached_image_.Get()) {
    return;
  }
  layout_object_->ImageChanged();
  if (!is_setting_image_) {
    RunStyleChangeCallbacks();
  }
}

bool LayoutImageResource::MayShowImage() const {
  return IsA<LayoutBox>(layout_object_.Get());
}

ImageVisibility LayoutImageResource::GetImageVisibility() const {
  // SVG's image has a box that is no LayoutBox, and so is never visible.
  const auto* const box = DynamicTo<LayoutBox>(layout_object_.Get());
  return box && IsContentBoxInView(*box) ? ImageVisibility::kVisible
                                         : ImageVisibility::kNotVisible;
}

NaturalSizingInfo NaturalDimensionsOf(const ImageHeader& image,
                                      RespectImageOrientationEnum orientation,
                                      float multiplier) {
  NaturalSizingInfo sizing_info =
      image.kind == ImageHeader::Kind::kSvg
          ? image.sizing
          : NaturalSizingInfo::MakeFixed(gfx::SizeF(image.Size(orientation)));
  if (multiplier != 1) {
    sizing_info.size = ApplyClampedZoom(sizing_info.size, multiplier);
  }
  return sizing_info;
}

}  // namespace mitto
