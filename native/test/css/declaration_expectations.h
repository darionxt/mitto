// What the tests of the properties expect of one declaration each.

#ifndef MITTO_TEST_CSS_DECLARATION_EXPECTATIONS_H_
#define MITTO_TEST_CSS_DECLARATION_EXPECTATIONS_H_

#include <initializer_list>
#include <string_view>

#include "mitto/css/css_parser_mode.h"

namespace mitto {

struct TestDeclaration {
  std::u16string_view text;
  // What a block of it alone holds, or the same text if it is empty.
  std::u16string_view expected = {};
};

// Expects DeclarationsText() of each declaration's block.
void ExpectDeclarations(std::initializer_list<TestDeclaration> declarations,
                        CssParserMode mode = CssParserMode::kHtmlStandardMode);

// Expects that each block holds nothing.
void ExpectRefused(std::initializer_list<std::u16string_view> declarations,
                   CssParserMode mode = CssParserMode::kHtmlStandardMode);

}  // namespace mitto

#endif  // MITTO_TEST_CSS_DECLARATION_EXPECTATIONS_H_
