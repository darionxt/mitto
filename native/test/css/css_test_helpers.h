// What the tests of CSS share, as Blink's css_test_helpers.h has it for its
// own.

#ifndef MITTO_TEST_CSS_CSS_TEST_HELPERS_H_
#define MITTO_TEST_CSS_CSS_TEST_HELPERS_H_

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"

namespace mitto {

class CssPropertyValueSet;
class CssValue;

// A context with no URL, of a document that is not secure, with the stable
// features and those in `enabled_features`, but for those in
// `disabled_features`.
scoped_refptr<const CssParserContext> MakeTestParserContext(
    CssParserMode mode = CssParserMode::kHtmlStandardMode,
    std::string_view disabled_features = {},
    std::string_view enabled_features = {});
// The same with `features`.
scoped_refptr<const CssParserContext> MakeTestParserContext(
    CssParserMode mode,
    const bindings::RuntimeFeatureSet& features);

// The declarations of a block, without its braces.
scoped_refptr<const CssPropertyValueSet> ParseTestDeclarations(
    std::u16string_view text,
    CssParserMode mode = CssParserMode::kHtmlStandardMode);

// Every declaration in the order of the set, such as "float: left; --a: b
// !important;".
std::u16string DeclarationsText(const CssPropertyValueSet& set);

// The value a property that is no shorthand takes from `text`, or null.
scoped_refptr<const CssValue> ParseTestValue(CssPropertyId property,
                                             std::u16string_view text,
                                             const CssParserContext& context);

}  // namespace mitto

#endif  // MITTO_TEST_CSS_CSS_TEST_HELPERS_H_
