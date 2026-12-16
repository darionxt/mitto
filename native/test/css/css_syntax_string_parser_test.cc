// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of Blink's CSSSyntaxStringParserTest.
//
// Upstream: third_party/blink/renderer/core/css/css_syntax_string_parser_test.cc

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Type = CssSyntaxType;
using Repeat = CssSyntaxRepeat;

std::optional<CssSyntaxDefinition> Parse(std::u16string_view syntax) {
  return CssSyntaxDefinition::FromString(syntax,
                                         bindings::RuntimeFeatureSet::Stable());
}

// Blink checks each component by itself. A failed check here prints them all.
void ExpectComponents(std::u16string_view syntax,
                      std::vector<CssSyntaxComponent> components) {
  SCOPED_TRACE(syntax);
  const std::optional<CssSyntaxDefinition> definition = Parse(syntax);
  ASSERT_TRUE(definition);
  EXPECT_EQ(CssSyntaxDefinition(std::move(components)).ToString(),
            definition->ToString());
}

void ExpectType(Type type, std::u16string_view syntax) {
  ExpectComponents(syntax, {{.type = type}});
}

void ExpectIdent(std::u16string ident, std::u16string_view syntax) {
  ExpectComponents(syntax, {{.type = Type::kIdent, .ident = std::move(ident)}});
}

void ExpectInvalid(std::u16string_view syntax) {
  SCOPED_TRACE(syntax);
  EXPECT_FALSE(Parse(syntax));
}

TEST(CssSyntaxStringParserTest, UniversalDescriptor) {
  EXPECT_TRUE(CssSyntaxDefinition::CreateUniversal().IsUniversal());
  for (const char16_t* syntax :
       {u"*", u" * ", u"\r*\r\n", u"\f*\f", u" \n\t\r\f*"}) {
    SCOPED_TRACE(std::u16string_view(syntax));
    const std::optional<CssSyntaxDefinition> definition = Parse(syntax);
    ASSERT_TRUE(definition);
    EXPECT_TRUE(*definition == CssSyntaxDefinition::CreateUniversal());
  }
}

TEST(CssSyntaxStringParserTest, ValidDataType) {
  ExpectType(Type::kLength, u"<length>");
  ExpectType(Type::kNumber, u"<number>");
  ExpectType(Type::kPercentage, u"<percentage>");
  ExpectType(Type::kLengthPercentage, u"<length-percentage>");
  ExpectType(Type::kColor, u"<color>");
  ExpectType(Type::kImage, u"<image>");
  ExpectType(Type::kUrl, u"<url>");
  ExpectType(Type::kInteger, u"<integer>");
  ExpectType(Type::kAngle, u"<angle>");
  ExpectType(Type::kTime, u"<time>");
  ExpectType(Type::kResolution, u"<resolution>");
  ExpectType(Type::kTransformFunction, u"<transform-function>");
  ExpectType(Type::kTransformList, u"<transform-list>");
  ExpectType(Type::kCustomIdent, u"<custom-ident>");

  for (const char16_t* syntax :
       {u" <number>", u"\r\n<number>", u"  \t <number>", u"<number> ",
        u"<number>\n", u"<number>\r\n", u"\f<number>\f"}) {
    ExpectType(Type::kNumber, syntax);
  }
}

TEST(CssSyntaxStringParserTest, InvalidDataType) {
  ExpectInvalid(u"< length>");
  ExpectInvalid(u"<length >");
  ExpectInvalid(u"<\tlength >");
  ExpectInvalid(u"<");
  ExpectInvalid(u">");
  ExpectInvalid(u"<>");
  ExpectInvalid(u"< >");
  ExpectInvalid(u"<length");
  ExpectInvalid(u"<\\61>");
  ExpectInvalid(u" <\\61> ");

  // Syntactically valid, but names unsupported data types.
  ExpectInvalid(u"<unsupported>");
  ExpectInvalid(u"<lengths>");
}

TEST(CssSyntaxStringParserTest, Idents) {
  ExpectIdent(u"foo", u"foo");
  ExpectIdent(u"foo", u" foo");
  ExpectIdent(u"foo", u"foo ");
  ExpectIdent(u"foo", u"\t\rfoo ");
  ExpectIdent(u"_foo", u"_foo ");
  ExpectIdent(u"foo-bar", u"foo-bar");
  ExpectIdent(u"abc", u"\\61 b\\63");
  ExpectIdent(u"azc", u"\\61z\\63");
}

TEST(CssSyntaxStringParserTest, InvalidIdents) {
  ExpectInvalid(u"-foo");
  ExpectInvalid(u"007");

  ExpectInvalid(u"initial");
  ExpectInvalid(u"inherit");
  ExpectInvalid(u"unset");
  ExpectInvalid(u"default");
  ExpectInvalid(u"revert");
}

TEST(CssSyntaxStringParserTest, Combinator) {
  ExpectComponents(u"<length> | <color>",
                   {{.type = Type::kLength}, {.type = Type::kColor}});
  ExpectComponents(u"<integer> | foo | <color>",
                   {{.type = Type::kInteger},
                    {.type = Type::kIdent, .ident = u"foo"},
                    {.type = Type::kColor}});
  ExpectComponents(u"a|\\62|c", {{.type = Type::kIdent, .ident = u"a"},
                                 {.type = Type::kIdent, .ident = u"b"},
                                 {.type = Type::kIdent, .ident = u"c"}});
}

TEST(CssSyntaxStringParserTest, CombinatorWhitespace) {
  ExpectComponents(u"<length>|<color>",
                   {{.type = Type::kLength}, {.type = Type::kColor}});
  const std::vector<CssSyntaxComponent> components = {
      {.type = Type::kIdent, .ident = u"a"},
      {.type = Type::kColor},
      {.type = Type::kIdent, .ident = u"b"}};
  ExpectComponents(u"a|<color>|b", components);
  ExpectComponents(u"a\t\n|  <color>\r\n  |  b ", components);
}

TEST(CssSyntaxStringParserTest, InvalidCombinator) {
  ExpectInvalid(u"|<color>");
  ExpectInvalid(u"\f|  <color>");
  ExpectInvalid(u"a||b");
  ExpectInvalid(u"a|  |b");
  ExpectInvalid(u"a|\t|b");
  ExpectInvalid(u"|");
  ExpectInvalid(u"foo|");
  ExpectInvalid(u"foo||");
}

TEST(CssSyntaxStringParserTest, Multipliers) {
  ExpectComponents(u"<length>", {{.type = Type::kLength}});
  ExpectComponents(u"foo", {{.type = Type::kIdent, .ident = u"foo"}});
  ExpectComponents(u"<length>+", {{.type = Type::kLength,
                                   .repeat = Repeat::kSpaceSeparated}});
  ExpectComponents(u"<color>#",
                   {{.type = Type::kColor, .repeat = Repeat::kCommaSeparated}});
  ExpectComponents(u"foo#", {{.type = Type::kIdent,
                              .ident = u"foo",
                              .repeat = Repeat::kCommaSeparated}});
}

TEST(CssSyntaxStringParserTest, InvalidMultipliers) {
  ExpectInvalid(u"<length>*");
  ExpectInvalid(u"<length>?");
  ExpectInvalid(u"<length> +");
  ExpectInvalid(u"<color>\t#");
  ExpectInvalid(u"foo #");
  ExpectInvalid(u"foo{4}");

  // Stacking multipliers may supported in the future, but it's currently
  // not allowed by the spec.
  ExpectInvalid(u"<length>+#");
}

TEST(CssSyntaxStringParserTest, CombinatorWithMultipliers) {
  ExpectComponents(u"<length>+ | <color>#",
                   {{.type = Type::kLength, .repeat = Repeat::kSpaceSeparated},
                    {.type = Type::kColor, .repeat = Repeat::kCommaSeparated}});
  ExpectComponents(u"<length>+ | <color> | foo#",
                   {{.type = Type::kLength, .repeat = Repeat::kSpaceSeparated},
                    {.type = Type::kColor},
                    {.type = Type::kIdent,
                     .ident = u"foo",
                     .repeat = Repeat::kCommaSeparated}});
}

TEST(CssSyntaxStringParserTest, PreMultiplied) {
  // Multipliers may not be used on data type names that are pre-multiplied.
  ExpectInvalid(u"<transform-list>#");
  ExpectInvalid(u"<transform-list>+");
}

}  // namespace

}  // namespace mitto
