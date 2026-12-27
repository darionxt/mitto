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
// Upstream: third_party/blink/renderer/core/layout/layout_image_resource.h

#ifndef MITTO_LAYOUT_LAYOUT_IMAGE_RESOURCE_H_
#define MITTO_LAYOUT_LAYOUT_IMAGE_RESOURCE_H_

#include "mitto/dom/resource.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class LayoutObject;

// The image that a LayoutImage or a LayoutSVGImage shows. It is a client of the
// resource, as the box is an observer of it in Blink, so an image that still
// loads goes on to load while a box shows it, also after its element has asked
// for another one.
class LayoutImageResource : public cppgc::GarbageCollected<LayoutImageResource>,
                            public ResourceClient {
 public:
  LayoutImageResource();
  LayoutImageResource(const LayoutImageResource&) = delete;
  LayoutImageResource& operator=(const LayoutImageResource&) = delete;
  virtual ~LayoutImageResource();

  void Trace(cppgc::Visitor* visitor) const override;

  virtual void Initialize(LayoutObject* layout_object);
  virtual void Shutdown();

  void SetImageResource(Resource* new_image);
  Resource* CachedImage() const { return cached_image_.Get(); }
  virtual bool HasImage() const;
  virtual bool IsSizeAvailable() const;
  virtual bool ErrorOccurred() const;
  // Whether something tells it once the image changes.
  virtual bool HearsOfImage() const;

  // In layout's units for a zoom of `multiplier`.
  virtual NaturalSizingInfo GetNaturalDimensions(float multiplier) const;
  virtual RespectImageOrientationEnum ImageOrientation() const;

  // ResourceClient:
  void NotifyFinished(Resource& resource) override;
  bool MayShowImage() const override;
  ImageVisibility GetImageVisibility() const override;

 protected:
  LayoutObject& GetLayoutObject() const { return *layout_object_; }

 private:
  cppgc::Member<LayoutObject> layout_object_;
  cppgc::Member<Resource> cached_image_;
  // Whether SetImageResource() runs, which tells the box by itself.
  bool is_setting_image_ = false;
};

// The natural dimensions of an image that has loaded, for a zoom of
// `multiplier`.
NaturalSizingInfo NaturalDimensionsOf(const ImageHeader& image,
                                      RespectImageOrientationEnum orientation,
                                      float multiplier);

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_IMAGE_RESOURCE_H_
