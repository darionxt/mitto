// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2012 Samsung Electronics. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/image_input_type.cc

#include "mitto/dom/image_input_type.h"

#include "base/strings/strcat.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element_geometry.h"
#include "mitto/dom/event.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/image_loader.h"
#include "ui/gfx/geometry/size.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

ImageInputType::ImageInputType(HTMLInputElement& element)
    : BaseButtonInputType(Type::kImage, element) {}

bool ImageInputType::IsAutoDirectionalityFormAssociated() const {
  return false;
}

bool ImageInputType::NeedsShadowSubtree() const {
  return false;
}

void ImageInputType::AdjustStyle(ComputedStyleBuilder& builder) const {}

bool ImageInputType::IsFormDataAppendable() const {
  return true;
}

void ImageInputType::AppendToFormData(FormData& form_data) const {
  if (!GetElement().IsActivatedSubmit()) {
    return;
  }
  constexpr int kClickX = 0;
  constexpr int kClickY = 0;
  const std::u16string* const name = GetElement().FindAttribute(u"name");
  if (!name || name->empty()) {
    form_data.AppendFromElement(u"x", kClickX);
    form_data.AppendFromElement(u"y", kClickY);
    return;
  }
  form_data.AppendFromElement(base::StrCat({*name, u".x"}), kClickX);
  form_data.AppendFromElement(base::StrCat({*name, u".y"}), kClickY);
}

void ImageInputType::HandleDOMActivateEvent(Event& event) {
  if (GetElement().IsDisabledFormControl() || !GetElement().Form()) {
    return;
  }
  // The click's place, which Blink takes as a mouse event's offsetX and
  // offsetY, is 0,0 here, as a Page lays nothing out (roadmap, M9), and a
  // script's click() has none.
  const cppgc::Persistent<HTMLInputElement> element(&GetElement());
  // Event handlers can run.
  element->Form()->PrepareForSubmission(&event, element.Get());
  event.SetDefaultHandled();
}

std::optional<std::u16string> ImageInputType::ResultForDialogSubmit() const {
  // The click's place, "x,y".
  return u"0,0";
}

bool ImageInputType::CanBeSuccessfulSubmitButton() const {
  return true;
}

bool ImageInputType::SupportsValidation() const {
  return false;
}

void ImageInputType::SrcAttributeChanged() {
  if (!GetElement().GetDocument().ExecutionContextWindow()) {
    return;
  }
  GetElement().EnsureImageLoader().UpdateFromElement(
      ImageLoader::kUpdateIgnorePreviousError);
}

void ImageInputType::OnAttach() {
  if (use_fallback_content_) {
    return;
  }
  GetElement().EnsureImageLoader().UpdateFromElement();
}

void ImageInputType::EnsureFallbackContent() {
  // Its layout object is the alt text's, which loads nothing.
  use_fallback_content_ = true;
}

void ImageInputType::EnsurePrimaryContent() {
  if (!use_fallback_content_) {
    return;
  }
  use_fallback_content_ = false;
  // ReattachFallbackContent(): a connected one gets a layout object of the
  // image, which loads it again.
  if (GetElement().IsConnected()) {
    GetElement().RequestAttach();
  }
}

uint32_t ImageInputType::Width() const {
  if (!GetElement().GetLayoutObject()) {
    // Check the attribute first for an explicit pixel value.
    const std::u16string* const value = GetElement().FindAttribute(u"width");
    if (const std::optional<uint32_t> width =
            value ? ParseHTMLNonNegativeInteger(*value) : std::nullopt) {
      return *width;
    }

    // If the image is available, use its width.
    const ImageLoader* const image_loader = GetElement().GetImageLoader();
    if (image_loader && image_loader->GetContent()) {
      return image_loader->DensityCorrectedNaturalSize(1).width();
    }
  }
  return ContentBoxSizeOfImageInput(GetElement(),
                                    "HTMLInputElement.prototype.width")
      .width();
}

uint32_t ImageInputType::Height() const {
  if (!GetElement().GetLayoutObject()) {
    // Check the attribute first for an explicit pixel value.
    const std::u16string* const value = GetElement().FindAttribute(u"height");
    if (const std::optional<uint32_t> height =
            value ? ParseHTMLNonNegativeInteger(*value) : std::nullopt) {
      return *height;
    }

    // If the image is available, use its height.
    const ImageLoader* const image_loader = GetElement().GetImageLoader();
    if (image_loader && image_loader->GetContent()) {
      return image_loader->DensityCorrectedNaturalSize(1).height();
    }
  }
  return ContentBoxSizeOfImageInput(GetElement(),
                                    "HTMLInputElement.prototype.height")
      .height();
}

}  // namespace mitto
