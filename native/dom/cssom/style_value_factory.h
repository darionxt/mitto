// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Makes the Typed OM's values from the values of declarations and from text.
//
// Upstream: third_party/blink/renderer/core/css/cssom/style_value_factory.h
// Upstream: third_party/blink/renderer/core/css/cssom/style_value_factory.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_context.cc

#ifndef MITTO_DOM_CSSOM_STYLE_VALUE_FACTORY_H_
#define MITTO_DOM_CSSOM_STYLE_VALUE_FACTORY_H_

#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/heap_vector.h"

namespace mitto {

class CSSStyleValue;
class ExecutionContext;

using CSSStyleValueVector = HeapVector<CSSStyleValue>;

// The value of a property that is no list of values.
// https://drafts.css-houdini.org/css-typed-om-1/#reify-stylevalue
CSSStyleValue* StyleValueFromCssValue(const CssPropertyName& name,
                                      const CssValue& css_value);

// Appends the values that the list `css_value` holds, or the one value that the
// Typed OM has for all of it.
void AppendStyleValuesFromCssValue(const CssPropertyName& name,
                                   const CssValue& css_value,
                                   CSSStyleValueVector& result);

// Blink's CSSParserContext(const ExecutionContext&), in which the Typed OM
// parses text: of an HTML document in the standard mode, whose URLs resolve
// against the URL of `context`, not against a document's base URL.
scoped_refptr<const CssParserContext> ParserContextOf(
    const ExecutionContext& context);

// Appends the values that `css_text` is for the property, which is `name` or
// one of the longhands of the shorthand `name`. Returns false and appends
// nothing for what does not parse.
// https://drafts.css-houdini.org/css-typed-om-1/#parse-a-cssstylevalue
bool AppendStyleValuesFromString(const CssPropertyName& name,
                                 std::u16string_view css_text,
                                 const CssParserContext& context,
                                 CSSStyleValueVector& result);

// The values for the bindings to give to script. Their wrappers, which the
// current scope's handles hold, keep them alive there, as nothing sees the
// pointers of the result.
std::vector<CSSStyleValue*> ValuesForScript(const CSSStyleValueVector& values);

}  // namespace mitto

#endif  // MITTO_DOM_CSSOM_STYLE_VALUE_FACTORY_H_
