// Copyright (C) 1999 Lars Knoll <knoll@kde.org>
// Copyright (C) 1999 Antti Koivisto <koivisto@kde.org>
// Copyright (C) 2006 Allan Sandfeld Jensen <kde@carewolf.com>
// Copyright (C) 2006 Samuel Weinig <sam.weinig@gmail.com>
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010 Apple Inc.
//               All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_image_resource_style_image.h

#ifndef MITTO_LAYOUT_LAYOUT_IMAGE_RESOURCE_STYLE_IMAGE_H_
#define MITTO_LAYOUT_LAYOUT_IMAGE_RESOURCE_STYLE_IMAGE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/resource.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_image.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CssCrossfadeValue;
class CssValue;
class Document;
class LayoutImage;
class LayoutObject;
class StyleImages;

// The image of a style that `content` or `list-style-image` names. Its loads
// come from the document's StyleImages, which has them only after the boxes of
// an update, so one that is new there waits for them.
class LayoutImageResourceStyleImage final : public LayoutImageResource {
 public:
  // `is_observed` says whether another box, which was there before that of the
  // image, observes `style_image` too.
  explicit LayoutImageResourceStyleImage(
      scoped_refptr<const StyleImage> style_image,
      bool is_observed = false);
  ~LayoutImageResourceStyleImage() override;

  void Trace(cppgc::Visitor* visitor) const override;

  const StyleImage& GetStyleImage() const { return *style_image_; }

  // StyleImages has loaded what the styles named until now.
  void DidLoadStyleImages();

  // LayoutImageResource:
  void Initialize(LayoutObject* layout_object) override;
  void Shutdown() override;
  bool HasImage() const override;
  bool IsSizeAvailable() const override;
  bool ErrorOccurred() const override;
  bool HearsOfImage() const override;
  NaturalSizingInfo GetNaturalDimensions(float multiplier) const override;
  RespectImageOrientationEnum ImageOrientation() const override;

  // ResourceClient:
  void NotifyFinished(Resource& resource) override;
  ImageVisibility GetImageVisibility() const override;

 private:
  // Its box, which is always one of an image.
  LayoutImage& GetLayoutImage() const;
  StyleImages& GetStyleImages() const;
  // Becomes a client of each resource that shows in `value`, and returns
  // whether all of them have been asked for.
  bool AddResourcesOf(const CssValue& value);
  void RemoveResources();
  void TellBox();

  const scoped_refptr<const StyleImage> style_image_;
  // StyleCrossfadeImage::AddClient(): the first client of a cross-fade is the
  // only one that hears of images that are there already. The others hear once
  // another of its images comes, and are 0 by 0 until then. Any other image
  // tells each of its clients.
  bool hears_of_present_images_;
  // The cross-fade that this is a client of, or null.
  scoped_refptr<const CssCrossfadeValue> crossfade_;
  HeapVector<Resource> resources_;
  // Whether it adds itself to resources, which may have ended.
  bool is_adding_ = false;
};

// Whether some part of `image` has failed to load in `document`.
bool HasStyleImageFailed(const StyleImage& image, Document& document);
// StyleImage::CanRender(): whether it has loaded all that it takes.
bool CanRenderStyleImage(const StyleImage& image, const StyleImages& images);
// StyleImage::GetNaturalSizingInfo(), in layout's units for a zoom of
// `multiplier`.
NaturalSizingInfo StyleImageSizingInfo(const StyleImage& image,
                                       const StyleImages& images,
                                       float multiplier,
                                       RespectImageOrientationEnum orientation);

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_IMAGE_RESOURCE_STYLE_IMAGE_H_
