// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2003, 2004, 2005, 2006, 2008, 2009, 2010, 2011 Apple Inc.
//               All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_image.cc
// Upstream: third_party/blink/renderer/core/layout/layout_replaced.cc

#include "mitto/layout/layout_image.h"

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/layout_tree_builder.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/layout/layout_view.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"

namespace mitto {

LayoutImage::LayoutImage(Element* element) : LayoutReplaced(element) {}

// static
LayoutImage* LayoutImage::CreateAnonymous(Document& document) {
  auto* const image = bindings::MakeGarbageCollected<LayoutImage>(nullptr);
  image->SetDocumentForAnonymous(document);
  return image;
}

LayoutImage::~LayoutImage() = default;

void LayoutImage::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(image_resource_);
  LayoutReplaced::Trace(visitor);
}

const char* LayoutImage::GetName() const {
  return "LayoutImage";
}

bool LayoutImage::IsLayoutImage() const {
  return true;
}

bool LayoutImage::IsImage() const {
  return true;
}

void LayoutImage::SetImageResource(LayoutImageResource* image_resource) {
  DCHECK(!image_resource_);
  image_resource_ = image_resource;
  image_resource_->Initialize(this);
}

void LayoutImage::WillBeDestroyed() {
  DCHECK(image_resource_);
  image_resource_->Shutdown();

  LayoutReplaced::WillBeDestroyed();
}

void LayoutImage::StyleDidChange(const ComputedStyle* old_style,
                                 const ComputedStyle& new_style) {
  LayoutReplaced::StyleDidChange(old_style, new_style);

  const float old_zoom = old_style ? old_style->EffectiveZoom() : 1;
  const RespectImageOrientationEnum old_orientation =
      old_style ? old_style->ImageOrientation() : kRespectImageOrientation;
  // An image may be there before the first style, and Blink's box has heard of
  // it by then. It never hears of a generated one, which has no size of its own
  // only once one of the other two changes, and is 0 by 0 until then.
  if (new_style.EffectiveZoom() != old_zoom ||
      new_style.ImageOrientation() != old_orientation ||
      (!old_style && image_resource_ && image_resource_->HearsOfImage())) {
    NaturalSizeChanged();
  }
}

void LayoutImage::GeneratedImageFailed(bool is_at_once) {
  Element* const element = GetElement();
  // It shows its fallback content then, whatever its own image is. One that has
  // failed by the time its box is made leaves it with its own image, as
  // HTMLImageElement::CreateLayoutObject() and that of a video look at it.
  if (!is_at_once && element && element->HasHTMLTagName(u"img")) {
    static_cast<HTMLImageElement*>(element)
        ->EnsureFallbackForGeneratedContent();
    View()->GetBoxTree()->StyleImageFailed();
    return;
  }
  if (is_at_once && element &&
      (element->HasHTMLTagName(u"img") || element->HasHTMLTagName(u"video"))) {
    SetNeedsReattachLayoutTree(*element);
    View()->GetBoxTree()->StyleImageFailed();
    return;
  }
  ImageChanged();
}

void LayoutImage::NaturalSizeChanged() {
  if (image_resource_) {
    ImageChanged();
  }
}

void LayoutImage::ImageChanged() {
  if (!UpdateNaturalSizeIfNeeded()) {
    return;
  }
  SetIntrinsicLogicalWidthsDirty();
  if (NeedsLayoutOnNaturalSizeChange()) {
    SetNeedsLayout();
  }
}

bool LayoutImage::UpdateNaturalSizeIfNeeded() {
  PhysicalNaturalSizingInfo new_natural_dimensions;
  // If the image resource has no image or image dimensions then we set natural
  // dimensions of 0x0 ("represents nothing" per HTML spec).
  if (image_resource_->IsSizeAvailable()) {
    NaturalSizingInfo sizing_info =
        image_resource_->GetNaturalDimensions(Style().EffectiveZoom());
    sizing_info.size.Scale(image_device_pixel_ratio_);
    new_natural_dimensions =
        PhysicalNaturalSizingInfo::FromSizingInfo(sizing_info);
  }
  const bool dimensions_changed = natural_dimensions_ != new_natural_dimensions;
  if (!image_resource_->ErrorOccurred()) {
    natural_dimensions_ = new_natural_dimensions;
  }
  return dimensions_changed;
}

bool LayoutImage::NeedsLayoutOnNaturalSizeChange() const {
  // Flex layout algorithm uses the intrinsic image width/height even if
  // width/height are specified.
  if (IsFlexItem()) {
    return true;
  }

  const ComputedStyle& style = Style();
  const bool is_fixed_sized =
      style.LogicalWidth().IsFixed() && style.LogicalHeight().IsFixed() &&
      (style.LogicalMinWidth().IsFixed() || style.LogicalMinWidth().IsAuto()) &&
      (style.LogicalMaxWidth().IsFixed() || style.LogicalMaxWidth().IsNone());
  return !is_fixed_sized;
}

PhysicalNaturalSizingInfo LayoutImage::GetNaturalDimensions() const {
  return natural_dimensions_;
}

}  // namespace mitto
