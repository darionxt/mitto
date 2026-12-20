#include "mitto/test/css/css_test_helpers.h"

#include <utility>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"

namespace mitto {

scoped_refptr<const CssParserContext> MakeTestParserContext(
    CssParserMode mode,
    std::string_view disabled_features,
    std::string_view enabled_features) {
  bindings::RuntimeFeatureSet features = bindings::RuntimeFeatureSet::Stable();
  CHECK(!features.Enable(enabled_features));
  CHECK(!features.Disable(disabled_features));
  return MakeTestParserContext(mode, features);
}

scoped_refptr<const CssParserContext> MakeTestParserContext(
    CssParserMode mode,
    const bindings::RuntimeFeatureSet& features) {
  CssParserContext::Options options(features);
  options.mode = mode;
  options.is_html_document = true;
  return base::MakeRefCounted<CssParserContext>(std::move(options));
}

scoped_refptr<const CssPropertyValueSet> ParseTestDeclarations(
    std::u16string_view text,
    CssParserMode mode) {
  return ParseInlineStyleDeclaration(text, *MakeTestParserContext(mode));
}

std::u16string DeclarationsText(const CssPropertyValueSet& set) {
  std::u16string text;
  for (const CssPropertyValue& property : set.Properties()) {
    base::StrAppend(
        &text, {text.empty() ? u"" : u" ", property.name().ToString(), u": ",
                property.Value().CssText(),
                property.IsImportant() ? u" !important;" : u";"});
  }
  return text;
}

scoped_refptr<const CssValue> ParseTestValue(CssPropertyId property,
                                             std::u16string_view text,
                                             const CssParserContext& context) {
  const auto set =
      base::MakeRefCounted<MutableCssPropertyValueSet>(context.mode());
  if (ParseCssValue(*set, property, text, /*important=*/false, context) ==
      MutableCssPropertyValueSet::SetResult::kParseError) {
    return nullptr;
  }
  CHECK_EQ(set->size(), 1u);
  return set->Properties().front().ValueRef();
}

}  // namespace mitto
