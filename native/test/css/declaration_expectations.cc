#include "mitto/test/css/declaration_expectations.h"

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

void ExpectDeclarations(std::initializer_list<TestDeclaration> declarations,
                        CssParserMode mode) {
  for (const TestDeclaration& declaration : declarations) {
    SCOPED_TRACE(declaration.text);
    EXPECT_EQ(
        declaration.expected.empty() ? declaration.text : declaration.expected,
        DeclarationsText(*ParseTestDeclarations(declaration.text, mode)));
  }
}

void ExpectRefused(std::initializer_list<std::u16string_view> declarations,
                   CssParserMode mode) {
  for (const std::u16string_view declaration : declarations) {
    SCOPED_TRACE(declaration);
    EXPECT_EQ(u"", DeclarationsText(*ParseTestDeclarations(declaration, mode)));
  }
}

}  // namespace mitto
