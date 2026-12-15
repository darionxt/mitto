// Feeds any input to the CSS parser, which reads the style sheets of a page and
// what its scripts give CSS.supports() and the style attribute.
//
// The first byte says how. Its two low bits pick what the rest is: a style
// sheet, the declarations of a style attribute, the condition of
// CSS.supports(), or a sheet with features on that change which selectors and
// at-rules parse. The next bit puts the parser in quirks mode, and the high bit
// says whether the rest is UTF-16, little-endian and with any code units,
// rather than UTF-8.
//
// A sheet's rules must stand where the parser may put them: those of nested
// declarations only in a group rule or a style rule, keyframes only in
// @keyframes, margins only in @page, and the statements that lead a sheet only
// in their own lists. The same input must parse the same way again.

#include "mitto/css/css_parser.h"

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/strings/string_view_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/style_rule.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/css/style_sheet_text.h"

namespace {

using mitto::CssParserContext;
using mitto::CssParserMode;
using mitto::StyleRuleBase;

enum class Input : uint8_t {
  kStyleSheet,
  kStyleAttribute,
  kSupportsCondition,
  kStyleSheetWithFeatures,
};

constexpr char kFeatures[] =
    "CSSCaseSensitiveSelector,CSSLangExtendedRanges,CSSMixins,RouteMatching,"
    "SerializeInvalidSelectorsInForgivingSelectorList";

// What a list of rules is in.
enum class Parent : uint8_t { kSheet, kGroup, kStyleRule, kPage };

void CheckRules(const mitto::StyleRuleList& rules,
                Parent parent,
                bool in_style_rule) {
  using Type = StyleRuleBase::Type;
  for (const scoped_refptr<const StyleRuleBase>& rule : rules) {
    CHECK(rule);
    switch (rule->type()) {
      case Type::kImport:
      case Type::kNamespace:
      case Type::kKeyframe:
        NOTREACHED();
      case Type::kPageMargin:
        CHECK(parent == Parent::kPage);
        break;
      case Type::kNestedDeclarations:
        CHECK(in_style_rule);
        break;
      case Type::kStyle: {
        const auto& style_rule = mitto::To<mitto::StyleRule>(*rule);
        CHECK(parent != Parent::kPage);
        CHECK(!style_rule.Selectors()->complexes.empty());
        CheckRules(style_rule.ChildRules(), Parent::kStyleRule,
                   /*in_style_rule=*/true);
        break;
      }
      case Type::kPage:
        CHECK(!in_style_rule);
        CheckRules(mitto::To<mitto::StyleRulePage>(*rule).ChildRules(),
                   Parent::kPage, in_style_rule);
        break;
      case Type::kMedia:
      case Type::kSupports:
      case Type::kStartingStyle:
      case Type::kLayerBlock:
        CHECK(parent != Parent::kPage);
        CheckRules(mitto::To<mitto::StyleRuleGroup>(*rule).ChildRules(),
                   Parent::kGroup, in_style_rule);
        break;
      case Type::kLayerStatement:
      case Type::kUnparsed:
        CHECK(parent != Parent::kPage);
        break;
      case Type::kFontFace:
      case Type::kKeyframes:
      case Type::kProperty:
        CHECK(parent != Parent::kPage);
        CHECK(!in_style_rule);
        break;
    }
  }
}

void FuzzStyleSheet(std::u16string_view text,
                    const scoped_refptr<const CssParserContext>& context) {
  const std::unique_ptr<mitto::StyleSheetRules> rules =
      mitto::ParseStyleSheet(text, context);
  CheckRules(rules->child_rules, Parent::kSheet, /*in_style_rule=*/false);
  CHECK(mitto::StyleSheetText(*rules) ==
        mitto::StyleSheetText(*mitto::ParseStyleSheet(text, context)));
}

void FuzzStyleAttribute(std::u16string_view text,
                        const CssParserContext& context) {
  CHECK(mitto::DeclarationsText(
            *mitto::ParseInlineStyleDeclaration(text, context)) ==
        mitto::DeclarationsText(
            *mitto::ParseInlineStyleDeclaration(text, context)));
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  // SAFETY: libFuzzer says `data` holds `size` bytes.
  base::span<const uint8_t> bytes = UNSAFE_BUFFERS(base::span(data, size));
  if (bytes.empty()) {
    return 0;
  }
  const uint8_t how = bytes.take_first_elem();

  std::u16string text;
  if (how & 0x80) {
    while (bytes.size() >= 2) {
      const auto unit = bytes.take_first<2u>();
      text.push_back(static_cast<char16_t>(unit[0] | (unit[1] << 8)));
    }
  } else {
    text = base::UTF8ToUTF16(base::as_string_view(bytes));
  }

  const CssParserMode mode = (how & 0x04) ? CssParserMode::kHtmlQuirksMode
                                          : CssParserMode::kHtmlStandardMode;
  switch (static_cast<Input>(how & 0x03)) {
    case Input::kStyleSheet:
      FuzzStyleSheet(text, mitto::MakeTestParserContext(mode));
      break;
    case Input::kStyleAttribute:
      FuzzStyleAttribute(text, *mitto::MakeTestParserContext(mode));
      break;
    case Input::kSupportsCondition:
      mitto::ParseCssSupportsCondition(text,
                                       *mitto::MakeTestParserContext(mode));
      break;
    case Input::kStyleSheetWithFeatures:
      FuzzStyleSheet(text, mitto::MakeTestParserContext(
                               mode, /*disabled_features=*/{}, kFeatures));
      break;
  }
  return 0;
}
