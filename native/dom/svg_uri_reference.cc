// Copyright (C) 2004, 2005, 2008 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006 Rob Buis <buis@kde.org>
// Copyright (C) 2004, 2005, 2008, 2009 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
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

#include "mitto/dom/svg_uri_reference.h"

#include <optional>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/node.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/svg_element.h"
#include "url/gurl.h"
#include "url/url_util.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

class SVGElementReferenceObserver final : public IdTargetObserver {
 public:
  SVGElementReferenceObserver(SVGElement& element,
                              Node& scope,
                              const std::u16string& id)
      : IdTargetObserver(scope, id), element_(&element) {}

  void Trace(cppgc::Visitor* visitor) const override {
    IdTargetObserver::Trace(visitor);
    visitor->Trace(element_);
  }

  void IdTargetChanged() override { element_->ReferenceTargetChanged(); }

 private:
  // Blink's holds it weakly, from outside the registry.
  cppgc::Member<SVGElement> element_;
};

}  // namespace

bool IsSVGURIReferenceAttribute(const QualifiedName& name) {
  return name.local_name == u"href" &&
         (!name.namespace_uri ||
          *name.namespace_uri == html_names::kXlinkNamespace);
}

std::optional<std::u16string> SVGHrefString(const Element& element) {
  if (std::optional<std::u16string> href =
          element.GetAttributeNS(std::nullopt, u"href")) {
    return href;
  }
  return element.GetAttributeNS(std::u16string(html_names::kXlinkNamespace),
                                u"href");
}

bool IsLocalSVGReference(const std::u16string& href, const Document& document) {
  if (!href.empty() && href.front() == u'#') {
    return true;
  }
  return document.CompleteUrl(href).GetWithoutRef() ==
         GURL(document.url()).GetWithoutRef();
}

std::u16string SVGFragmentIdentifier(const std::optional<std::u16string>& href,
                                     const Document& document) {
  if (!href || !IsLocalSVGReference(*href, document)) {
    return std::u16string();
  }
  const GURL url = document.CompleteUrl(*href);
  return url.has_ref()
             ? std::u16string(
                   url::UrlEscapeDecoder(url.ref(),
                                         url::DecodeUrlMode::kUtf8OrIsomorphic)
                       .view())
             : std::u16string();
}

IdTargetObserver* ObserveSVGReferenceTarget(SVGElement& context_element,
                                            Node& scope,
                                            const std::u16string& id) {
  return bindings::MakeGarbageCollected<SVGElementReferenceObserver>(
      context_element, scope, id);
}

}  // namespace mitto
