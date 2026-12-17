// The computed values of what has a syntax instead of a property: registered
// custom properties, type() in attr(), and the arguments and results of
// functions.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.h

#ifndef MITTO_STYLE_REGISTERED_VALUE_H_
#define MITTO_STYLE_REGISTERED_VALUE_H_

#include "base/memory/scoped_refptr.h"

namespace mitto {

class CssParserContext;
class CssValue;
class CssVariableData;
struct ColorContext;

// `value` is one that CssSyntaxDefinition::Parse() gave, whose URLs are
// relative to that of `parser_context`, if it is not null.
// https://drafts.css-houdini.org/css-properties-values-api-1/#calculation-of-computed-values
scoped_refptr<const CssValue> ComputeRegisteredValue(
    const CssValue& value,
    const ColorContext& context,
    const CssParserContext* parser_context);

// What var() puts in for a computed value, whose lengths are in pixels, so that
// they mean the same wherever they go.
// https://drafts.css-houdini.org/css-properties-values-api-1/#substitution
scoped_refptr<const CssVariableData> RegisteredVariableData(
    const CssValue& value,
    bool is_animation_tainted,
    bool is_attr_tainted);

}  // namespace mitto

#endif  // MITTO_STYLE_REGISTERED_VALUE_H_
