// Copyright (C) 2004, 2005, 2008, 2009 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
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

// What the SVG elements that name a resource by its URL share, as Blink's
// SVGURIReference gives it: the attributes that name it, the URL that they
// give, and whether that names an element of the element's own document.
//
// Upstream: third_party/blink/renderer/core/svg/svg_uri_reference.h
// Upstream: third_party/blink/renderer/core/svg/svg_uri_reference.cc

#ifndef MITTO_DOM_SVG_URI_REFERENCE_H_
#define MITTO_DOM_SVG_URI_REFERENCE_H_

#include <optional>
#include <string>

namespace mitto {

class Document;
class Element;
class IdTargetObserver;
class Node;
class SVGElement;
struct QualifiedName;

// SVGURIReference::IsKnownAttribute(): href, or xlink:href.
bool IsSVGURIReferenceAttribute(const QualifiedName& name);

// SVGURIReference::HrefString(): href over the deprecated xlink:href, and
// nothing for neither, as Blink's null string, which is not an empty one.
std::optional<std::u16string> SVGHrefString(const Element& element);

// SVGURLReferenceResolver::IsLocal(): a URL that starts with '#', or that
// resolves to the document's own URL but for its fragment, as an empty one
// does, names an element of the document.
bool IsLocalSVGReference(const std::u16string& href, const Document& document);

// SVGURIReference::FragmentIdentifierFromIRIString(): the ID that a URL of an
// element of the document names, its escapes decoded, or an empty string for
// none and for any other URL.
std::u16string SVGFragmentIdentifier(const std::optional<std::u16string>& href,
                                     const Document& document);

// SVGURIReference::ObserveTarget(): calls the element's
// ReferenceTargetChanged() as another element of the tree of `scope` may have
// `id`, until the observer is unregistered.
IdTargetObserver* ObserveSVGReferenceTarget(SVGElement& context_element,
                                            Node& scope,
                                            const std::u16string& id);

}  // namespace mitto

#endif  // MITTO_DOM_SVG_URI_REFERENCE_H_
