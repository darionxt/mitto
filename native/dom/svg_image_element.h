// Copyright (C) 2004, 2005, 2006, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Rob Buis <buis@kde.org>
// Copyright (C) 2006 Alexander Kellett <lypanov@kde.org>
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
// The DOM's SVGImageElement: SVG's image, whose href an ImageLoader loads as
// Blink's SVGImageLoader does, as soon as it is set, in a document or out of
// one, with decode(), and SVG's load event or error once it has loaded.
// Blink draws it; a Page does not, but its box has the size of the image where
// the style names none.
//
// Upstream: third_party/blink/renderer/core/svg/svg_image_element.h
// Upstream: third_party/blink/renderer/core/svg/svg_image_element.cc
#ifndef MITTO_DOM_SVG_IMAGE_ELEMENT_H_
#define MITTO_DOM_SVG_IMAGE_ELEMENT_H_

#include <optional>
#include <string>

#include "mitto/dom/node.h"
#include "mitto/dom/svg_elements.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings
class ImageLoader;

class SVGImageElement final : public SVGGraphicsElement {
 public:
  static SVGImageElement* Create(Document& document);

  explicit SVGImageElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  SVGAnimatedLength* X();
  SVGAnimatedLength* Y();
  SVGAnimatedLength* Width();
  SVGAnimatedLength* Height();
  v8::Local<v8::Promise> Decode(bindings::ExceptionState& exception_state);

  // What ImageLoader reads: href, or else xlink:href, null for neither.
  std::optional<std::u16string> ImageSourceURL() const;
  const ImageLoader* GetImageLoader() const { return image_loader_.Get(); }
  void DispatchErrorEvent();

  // SVGElement's: whether its image has loaded, and no update or event of
  // its loader waits.
  bool HaveLoadedRequiredResources() override;
  // Node's.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  // Element's: a change of the crossorigin attribute's state loads the image
  // again.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

 protected:
  // SVGElement's: a change of href or xlink:href loads the image again.
  void SvgAttributeChanged(const QualifiedName& name) override;
  bool IsStructurallyExternal() const override;
  void DidCloneAttributes() override;
  void DidAttachBoxes() override;
  // Node's: the image is loaded again for the new document.
  void DidMoveToNewDocument(Document& old_document) override;

 private:
  cppgc::Member<ImageLoader> image_loader_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SVG_IMAGE_ELEMENT_H_
