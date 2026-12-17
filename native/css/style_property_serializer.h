// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2011 Research In Motion Limited. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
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
// Writes declarations as CSSOM does: the block that `cssText` gives, with the
// shorthands that its longhands make up, and the value of one shorthand:
// https://drafts.csswg.org/cssom/#serialize-a-css-declaration-block
//
// Blink's StylePropertySerializer, as far as the values of the longhands parse
// here: a shorthand with one that properties.gni names is written where they
// all have the same CSS-wide keyword or come from one value with references,
// and, like `background`, where that one may be `initial` beside others.
//
// Upstream: third_party/blink/renderer/core/css/style_property_serializer.h
// Upstream: third_party/blink/renderer/core/css/style_property_serializer.cc

#ifndef MITTO_CSS_STYLE_PROPERTY_SERIALIZER_H_
#define MITTO_CSS_STYLE_PROPERTY_SERIALIZER_H_

#include <optional>
#include <string>

#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property_id.h"

namespace mitto {

class CssPropertyValueSet;

// Every declaration, such as "margin: 1px; color: red !important;".
std::u16string SerializeDeclarations(
    const CssPropertyValueSet& declarations,
    const bindings::RuntimeFeatureSet& features);

// The value of `shorthand`, which is no `all`, or "" if a declaration of it
// cannot say what its longhands are set to. Where Blink has no string at all
// for that, as for `border` with an image, there is nothing, and the property
// then counts as one that is not set.
std::optional<std::u16string> SerializeShorthand(
    const CssPropertyValueSet& declarations,
    CssPropertyId shorthand,
    const bindings::RuntimeFeatureSet& features);

}  // namespace mitto

#endif  // MITTO_CSS_STYLE_PROPERTY_SERIALIZER_H_
