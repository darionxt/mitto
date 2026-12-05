/*
 * Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
 * Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public License
 * along with this library; see the file COPYING.LIB.  If not, write to
 * the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301, USA.
 */

// The DOM's SVGFEImageElement: SVG's feImage, which loads the image that its
// href names as Blink's does, once it is in a document of a window, wherever
// it is there: a request of an image, mode no-cors, which holds the document's
// load event back while it loads, and whose entry of the Performance Timeline
// says "other", as Blink's filter makes of the local name it gives. A href
// that names an element of its own document loads nothing, and leaving the
// document lets the load go, as Blink cancels a load that nothing uses any
// more. Blink draws the image into a filter and fires no event at the element
// for it; a Page draws nothing.
//
// Upstream: third_party/blink/renderer/core/svg/svg_fe_image_element.h
// Upstream: third_party/blink/renderer/core/svg/svg_fe_image_element.cc
// Upstream: third_party/blink/renderer/core/svg/svg_uri_reference.cc

#ifndef MITTO_DOM_SVG_FE_IMAGE_ELEMENT_H_
#define MITTO_DOM_SVG_FE_IMAGE_ELEMENT_H_

#include "mitto/dom/resource.h"
#include "mitto/dom/svg_elements.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class SVGFEImageElement final : public SVGFilterPrimitiveStandardAttributes,
                                public ResourceClient {
 public:
  static SVGFEImageElement* Create(Document& document);

  explicit SVGFEImageElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // ResourceClient's: the end of the image's load changes nothing that a Page
  // has, as Blink's ImageNotifyFinished() only lays the filter out again.
  void NotifyFinished(Resource& resource) override {}

  // Node's: going into a document loads the image, and leaving it lets the
  // load go.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;

 protected:
  // SVGElement's: a change of href or xlink:href loads the image again.
  void SvgAttributeChanged(const QualifiedName& name) override;

 private:
  // Blink's BuildPendingResource(), FetchImageResource() and
  // ClearImageResource().
  void BuildPendingResource();
  void FetchImageResource();
  void ClearImageResource();

  cppgc::Member<Resource> cached_image_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SVG_FE_IMAGE_ELEMENT_H_
