// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2006 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc.
//               All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_image.h

#ifndef MITTO_LAYOUT_LAYOUT_IMAGE_H_
#define MITTO_LAYOUT_LAYOUT_IMAGE_H_

#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/natural_sizing_info.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class LayoutImageResource;

// The box of an image: of an <img>, an image button, an <object> or <embed> of
// an image's type, or what `content` or `list-style-image` names. Those of a
// <video> and an <audio> derive from it.
class LayoutImage : public LayoutReplaced {
 public:
  explicit LayoutImage(Element* element);
  // One that no element has.
  static LayoutImage* CreateAnonymous(Document& document);
  ~LayoutImage() override;
  void Trace(cppgc::Visitor* visitor) const override;

  const char* GetName() const override;
  bool IsLayoutImage() const final;
  bool IsImage() const override;

  void SetImageResource(LayoutImageResource* image_resource);
  LayoutImageResource* ImageResource() const { return image_resource_.Get(); }

  // Whether `content` gave the image, and not the element's own loader.
  bool IsGeneratedContent() const { return is_generated_content_; }
  void SetIsGeneratedContent() { is_generated_content_ = true; }

  // One over the density that `srcset` gave the image of the element's own
  // loader. The image of a style has a resolution of its own.
  void SetImageDevicePixelRatio(float ratio) {
    image_device_pixel_ratio_ = ratio;
  }
  float ImageDevicePixelRatio() const { return image_device_pixel_ratio_; }

  // The image has another state or another size.
  void ImageChanged() override;
  // The image that the style gave has failed. `is_at_once` says whether it did
  // as it was loaded, as that of a `data:` URL does. Blink loads it before it
  // makes the box, so its element knows by then.
  virtual void GeneratedImageFailed(bool is_at_once);
  // Something that the natural size goes by, beside the image, has changed.
  virtual void NaturalSizeChanged();

  PhysicalNaturalSizingInfo GetNaturalDimensions() const override;

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;
  void WillBeDestroyed() override;

  // As the image last gave it, or a derived class.
  PhysicalNaturalSizingInfo natural_dimensions_;

 private:
  // Whether it is another one than before.
  bool UpdateNaturalSizeIfNeeded();
  bool NeedsLayoutOnNaturalSizeChange() const;

  cppgc::Member<LayoutImageResource> image_resource_;
  float image_device_pixel_ratio_ = 1;
  bool is_generated_content_ = false;
};

template <>
struct DowncastTraits<LayoutImage> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutImage();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_IMAGE_H_
