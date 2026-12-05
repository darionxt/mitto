/*
 * Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
 * Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
 * Copyright (C) 2010 Dirk Schulze <krit@webkit.org>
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

#include "mitto/dom/svg_fe_image_element.h"

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_svg_fe_image_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/resource_fetcher.h"
#include "url/gurl.h"

namespace mitto {
namespace {

// SVGURIReference::IsKnownAttribute(): href, or xlink:href.
bool IsHrefAttribute(const QualifiedName& name) {
  return name.local_name == u"href" &&
         (!name.namespace_uri ||
          *name.namespace_uri == html_names::kXlinkNamespace);
}

// SVGURIReference::HrefString(): href over the deprecated xlink:href, empty
// for neither.
std::u16string HrefString(const Element& element) {
  if (std::optional<std::u16string> href =
          element.GetAttributeNS(std::nullopt, u"href")) {
    return *href;
  }
  return element
      .GetAttributeNS(std::u16string(html_names::kXlinkNamespace), u"href")
      .value_or(u"");
}

// SVGURLReferenceResolver::IsLocal(): a URL that starts with '#', or that
// resolves to the document's own URL but for its fragment, as an empty one
// does, names an element of the document.
bool IsLocalReference(const std::u16string& href, const Document& document) {
  if (!href.empty() && href.front() == u'#') {
    return true;
  }
  return document.CompleteUrl(href).GetWithoutRef() ==
         GURL(document.url()).GetWithoutRef();
}

}  // namespace

// static
SVGFEImageElement* SVGFEImageElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<SVGFEImageElement>(document);
}

SVGFEImageElement::SVGFEImageElement(Document& document)
    : SVGFilterPrimitiveStandardAttributes(document, u"feImage") {}

const bindings::WrapperTypeInfo* SVGFEImageElement::GetWrapperTypeInfo() const {
  return &bindings::V8SVGFEImageElement::kWrapperTypeInfo;
}

void SVGFEImageElement::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(cached_image_);
  SVGFilterPrimitiveStandardAttributes::Trace(visitor);
}

Node::InsertionNotificationRequest SVGFEImageElement::InsertedInto(
    Node& insertion_point) {
  SVGFilterPrimitiveStandardAttributes::InsertedInto(insertion_point);
  BuildPendingResource();
  return InsertionNotificationRequest::kInsertionDone;
}

void SVGFEImageElement::RemovedFrom(Node& insertion_point) {
  SVGFilterPrimitiveStandardAttributes::RemovedFrom(insertion_point);
  if (insertion_point.IsConnected()) {
    ClearImageResource();
  }
}

void SVGFEImageElement::SvgAttributeChanged(const QualifiedName& name) {
  if (IsHrefAttribute(name)) {
    BuildPendingResource();
  }
}

void SVGFEImageElement::BuildPendingResource() {
  ClearImageResource();
  if (!IsConnected()) {
    return;
  }
  // A href that names an element of the document draws that element, which
  // Blink observes for its drawing alone, and loads nothing.
  if (!IsLocalReference(HrefString(*this), GetDocument())) {
    FetchImageResource();
  }
}

void SVGFEImageElement::FetchImageResource() {
  // ImageResourceContent::Fetch(): an image, as an img's is, with the
  // element's local name as its initiator. A document of no window fetches
  // nothing, as Blink's documents of no frame do not.
  FetchParameters params;
  params.url = GetDocument().CompleteUrl(HrefString(*this));
  params.type = ResourceType::kImage;
  params.initiator_name = LocalName();
  cached_image_ = GetDocument().Fetcher().RequestResource(params);
  if (cached_image_) {
    cached_image_->AddClient(this);
  }
}

void SVGFEImageElement::ClearImageResource() {
  if (!cached_image_) {
    return;
  }
  cached_image_->RemoveClient(this);
  cached_image_ = nullptr;
}

}  // namespace mitto
