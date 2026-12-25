// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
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
// The declarations that the attributes of an element stand for, such as
// `width` and `bgcolor`: presentational hints, which come after the user
// agent's rules and before the author's.
//
// Blink has each class of element say which attributes it maps. Here one table
// has them all by the element's name, as nothing else asks the classes.
//
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/html/html_element.cc

#ifndef MITTO_DOM_PRESENTATIONAL_HINTS_H_
#define MITTO_DOM_PRESENTATIONAL_HINTS_H_

#include <optional>
#include <string_view>

#include "base/memory/scoped_refptr.h"

namespace mitto {

class Color;
class CssPropertyValueSet;
class Element;
struct QualifiedName;

// Whether the attribute of `element` may give it a style with an image that
// loads, which its document has to know before it asks for a style.
bool MayStandForImage(const Element& element,
                      const QualifiedName& name,
                      std::u16string_view value);

// Element::PresentationAttributeStyle(): what each attribute of `element`
// stands for by itself, or null for nothing.
scoped_refptr<const CssPropertyValueSet> PresentationAttributeStyle(
    const Element& element);

// Element::AdditionalPresentationAttributeStyle(): what a table and its parts
// get from several attributes of the table together, or null.
scoped_refptr<const CssPropertyValueSet> AdditionalPresentationAttributeStyle(
    const Element& element);

// HTMLElement::HasDirectionAuto(): whether the direction of `element` is that
// of its text.
bool HasDirectionAuto(const Element& element);

// HTMLElement::ParseColorWithLegacyRules(): the color that an attribute names,
// which is one for almost any text.
std::optional<Color> ParseColorWithLegacyRules(std::u16string_view value);

}  // namespace mitto

#endif  // MITTO_DOM_PRESENTATIONAL_HINTS_H_
