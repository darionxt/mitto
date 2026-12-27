// Copyright (C) 2007, 2008, 2009 Apple Computer, Inc.
// Copyright (C) 2010, 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2013 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/editing_style.h"

#include <stddef.h>

#include <algorithm>
#include <string>
#include <string_view>

#include "base/check_op.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"

namespace mitto {
namespace {

bool IsEditingProperty(CssPropertyId id) {
  switch (id) {
    case CssPropertyId::kBackgroundColor:
    case CssPropertyId::kColor:
    case CssPropertyId::kFontFamily:
    case CssPropertyId::kFontSize:
    case CssPropertyId::kFontStyle:
    case CssPropertyId::kFontVariantLigatures:
    case CssPropertyId::kFontVariantCaps:
    case CssPropertyId::kFontWeight:
    case CssPropertyId::kLetterSpacing:
    case CssPropertyId::kOrphans:
    case CssPropertyId::kTextAlign:
    case CssPropertyId::kTextDecorationLine:
    case CssPropertyId::kTextIndent:
    case CssPropertyId::kTextTransform:
    case CssPropertyId::kWidows:
    case CssPropertyId::kWordSpacing:
    case CssPropertyId::kWebkitTextFillColor:
    case CssPropertyId::kWebkitTextStrokeColor:
    case CssPropertyId::kWebkitTextStrokeWidth:
    case CssPropertyId::kCaretColor:
    case CssPropertyId::kTextWrapMode:
    case CssPropertyId::kWhiteSpaceCollapse:
      return true;
    default:
      return false;
  }
}

}  // namespace

bool IsStyledSpanOrHtmlEquivalent(const Element& element) {
  static constexpr std::u16string_view kEquivalents[] = {
      u"span", u"b",  u"strong", u"sub", u"sup",
      u"i",    u"em", u"u",      u"s",   u"strike"};
  static constexpr std::u16string_view kFontAttributes[] = {u"color", u"face",
                                                            u"size"};
  const bool is_span_or_equivalent =
      std::ranges::any_of(kEquivalents, [&](std::u16string_view name) {
        return IsHTMLElementNamed(element, name);
      });

  const size_t attribute_count = element.attributes().size();
  if (!attribute_count) {
    // span, b, etc... without any attributes
    return is_span_or_equivalent;
  }

  size_t matched_attributes = 0;
  if (IsHTMLElementNamed(element, u"font")) {
    matched_attributes =
        std::ranges::count_if(kFontAttributes, [&](std::u16string_view name) {
          return element.HasAttribute(std::u16string(name));
        });
  }
  if (!is_span_or_equivalent && !matched_attributes) {
    // element is not a span, a html element equivalent, or font element.
    return false;
  }

  if (element.HasAttribute(u"style")) {
    if (const CssPropertyValueSet* const style = element.InlineStyle()) {
      if (!std::ranges::all_of(
              style->Properties(), [](const CssPropertyValue& property) {
                return IsEditingProperty(property.PropertyId());
              })) {
        return false;
      }
    }
    ++matched_attributes;
  }

  // font with color attribute, span with style attribute, etc...
  DCHECK_LE(matched_attributes, attribute_count);
  return matched_attributes >= attribute_count;
}

}  // namespace mitto
