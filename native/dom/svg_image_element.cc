// Copyright (C) 2004, 2005, 2006, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Rob Buis <buis@kde.org>
// Copyright (C) 2006 Alexander Kellett <lypanov@kde.org>
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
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

#include "mitto/dom/svg_image_element.h"

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_svg_image_element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/fetcher.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/image_loader.h"
#include "mitto/layout/layout_object.h"

namespace mitto {
namespace {

// SVGURIReference::IsKnownAttribute(): href, or xlink:href.
bool IsHrefAttribute(const QualifiedName& name) {
  return name.local_name == u"href" &&
         (!name.namespace_uri ||
          *name.namespace_uri == html_names::kXlinkNamespace);
}

}  // namespace

// static
SVGImageElement* SVGImageElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<SVGImageElement>(document);
}

SVGImageElement::SVGImageElement(Document& document)
    : SVGGraphicsElement(document, u"image"),
      image_loader_(bindings::MakeGarbageCollected<ImageLoader>(*this)) {}

const bindings::WrapperTypeInfo* SVGImageElement::GetWrapperTypeInfo() const {
  return &bindings::V8SVGImageElement::kWrapperTypeInfo;
}

void SVGImageElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(image_loader_);
  SVGGraphicsElement::Trace(visitor);
}

Node::InsertionNotificationRequest SVGImageElement::InsertedInto(
    Node& insertion_point) {
  image_loader_->DidInsertElement();
  return SVGGraphicsElement::InsertedInto(insertion_point);
}

SVGAnimatedLength* SVGImageElement::X() {
  return AnimatedLength(u"x", SVGLengthMode::kWidth,
                        SVGAnimatedLength::Initial::kUnitlessZero);
}

SVGAnimatedLength* SVGImageElement::Y() {
  return AnimatedLength(u"y", SVGLengthMode::kHeight,
                        SVGAnimatedLength::Initial::kUnitlessZero);
}

SVGAnimatedLength* SVGImageElement::Width() {
  return AnimatedLength(u"width", SVGLengthMode::kWidth,
                        SVGAnimatedLength::Initial::kUnitlessZero);
}

SVGAnimatedLength* SVGImageElement::Height() {
  return AnimatedLength(u"height", SVGLengthMode::kHeight,
                        SVGAnimatedLength::Initial::kUnitlessZero);
}

v8::Local<v8::Promise> SVGImageElement::Decode(
    bindings::ExceptionState& exception_state) {
  return image_loader_->Decode(exception_state);
}

std::optional<std::u16string> SVGImageElement::ImageSourceURL() const {
  // HrefString(): href over the deprecated xlink:href.
  if (std::optional<std::u16string> href =
          GetAttributeNS(std::nullopt, u"href")) {
    return href;
  }
  return GetAttributeNS(std::u16string(html_names::kXlinkNamespace), u"href");
}

void SVGImageElement::DispatchErrorEvent() {
  // SVGImageLoader::DispatchErrorEvent().
  bindings::EventInit init;
  Event* const event = Event::Create(u"error", init);
  event->SetTrusted(true);
  DispatchEvent(event);
}

bool SVGImageElement::HaveLoadedRequiredResources() {
  return !image_loader_->HasPendingActivity();
}

void SVGImageElement::AttributeChanged(const QualifiedName& name,
                                       const std::u16string* old_value,
                                       const std::u16string* new_value) {
  SVGGraphicsElement::AttributeChanged(name, old_value, new_value);
  // ParseAttribute(): a change of the state, not of how it is written, is a
  // relevant mutation.
  if (name.namespace_uri || name.local_name != u"crossorigin") {
    return;
  }
  auto state = [](const std::u16string* value) {
    return CrossOriginAttributeFromValue(
        value ? std::optional<std::u16string>(*value) : std::nullopt);
  };
  if (state(old_value) != state(new_value)) {
    image_loader_->UpdateFromElement(ImageLoader::kUpdateIgnorePreviousError);
  }
}

void SVGImageElement::SvgAttributeChanged(const QualifiedName& name) {
  if (!name.namespace_uri &&
      (name.local_name == u"x" || name.local_name == u"y" ||
       name.local_name == u"width" || name.local_name == u"height" ||
       name.local_name == u"preserveAspectRatio")) {
    if (LayoutObject* const layout_object = GetLayoutObject()) {
      layout_object->SetNeedsLayout();
    }
    return;
  }
  if (IsHrefAttribute(name)) {
    image_loader_->UpdateFromElement(ImageLoader::kUpdateIgnorePreviousError);
    return;
  }
  SVGGraphicsElement::SvgAttributeChanged(name);
}

bool SVGImageElement::IsStructurallyExternal() const {
  return ImageSourceURL().has_value();
}

void SVGImageElement::DidCloneAttributes() {
  SVGGraphicsElement::DidCloneAttributes();
  // Element::CloneAttributesFrom(): each copied attribute changes as it would
  // be set, so a copy loads its image.
  for (const Attribute& attribute : attributes()) {
    if (IsHrefAttribute(attribute.name)) {
      image_loader_->UpdateFromElement(ImageLoader::kUpdateIgnorePreviousError);
    }
  }
}

void SVGImageElement::DidAttachBoxes() {
  if (GetLayoutObject()) {
    image_loader_->OnAttachLayoutTree();
  }
}

void SVGImageElement::DidMoveToNewDocument(Document& old_document) {
  image_loader_->ElementDidMoveToNewDocument();
  SVGGraphicsElement::DidMoveToNewDocument(old_document);
  image_loader_->UpdateFromElement(ImageLoader::kUpdateIgnorePreviousError);
}

}  // namespace mitto
