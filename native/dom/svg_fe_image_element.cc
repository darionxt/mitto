// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
// Copyright (C) 2010 Dirk Schulze <krit@webkit.org>
// Copyright (C) 2004, 2005, 2008 Nikolas Zimmermann <zimmermann@kde.org>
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

#include "mitto/dom/svg_fe_image_element.h"

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_svg_fe_image_element.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/document.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/svg_uri_reference.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/window.h"
#include "url/gurl.h"

namespace mitto {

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
  visitor->Trace(target_id_observer_);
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
    ClearResourceReferences();
  }
}

void SVGFEImageElement::SvgAttributeChanged(const QualifiedName& name) {
  if (IsSVGURIReferenceAttribute(name)) {
    BuildPendingResource();
  }
}

void SVGFEImageElement::ReferenceTargetChanged() {
  BuildPendingResource();
}

void SVGFEImageElement::BuildPendingResource() {
  ClearResourceReferences();
  if (!IsConnected()) {
    return;
  }
  // A href that names an element of the document draws that element, which
  // Blink observes for its drawing, and loads nothing. No href is Blink's null
  // string, which names nothing of the document and completes to no URL.
  const std::optional<std::u16string> href = SVGHrefString(*this);
  if (href && IsLocalSVGReference(*href, GetDocument())) {
    // Blink finds the element to draw it, which a Page does not.
    Node& scope = OriginatingTreeScopeOf(*this);
    if (const std::u16string id = SVGFragmentIdentifier(href, GetDocument());
        !id.empty()) {
      target_id_observer_ = ObserveSVGReferenceTarget(*this, scope, id);
    }
    return;
  }
  FetchImageResource(href);
}

void SVGFEImageElement::FetchImageResource(
    const std::optional<std::u16string>& href) {
  // ImageResourceContent::Fetch(): an image, as an img's is, with the
  // element's local name as its initiator. A document of no window fetches
  // nothing, as Blink's documents of no frame do not.
  FetchParameters params;
  params.url = href ? GetDocument().CompleteUrl(*href) : GURL();
  params.type = ResourceType::kImage;
  params.initiator_name = LocalName();
  // ResourceFetcher::PrepareRequest() blocks a URL that is not valid, the
  // null one of no href too, with ResourceForBlockedRequest(): no request,
  // but an entry, which the Page's fetcher leaves to its callers. Both go as
  // the text that Blink's KURL keeps of a URL that does not resolve, empty
  // for no href: first to the report-only policies, which check an empty URL
  // as the document's and report the other with no blocked URI, and then as
  // the entry's name.
  if (!params.url.is_valid()) {
    if (Window* const window = GetDocument().DefaultView()) {
      const GURL blocked =
          href ? GURL(GetDocument().UnresolvedUrlSpec(*href)) : GURL();
      window->CheckCSPForRequest(ContentSecurityPolicy::RequestContext::kImage,
                                 blocked);
      window->AddBlockedResourceTiming(blocked, params.initiator_name,
                                       /*render_blocking=*/false);
    }
    return;
  }
  cached_image_ = GetDocument().Fetcher().RequestResource(params);
  if (cached_image_) {
    cached_image_->AddClient(this);
  }
}

void SVGFEImageElement::ClearResourceReferences() {
  ClearImageResource();
  if (target_id_observer_) {
    target_id_observer_->Unregister();
    target_id_observer_ = nullptr;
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
