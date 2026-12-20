// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of Blink's CSSParserImplTest that are about the rules a sheet gives
// and need no property, at-rule or observer that native/css is without. Where
// Blink's use a property that it is without, these use others.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_impl_test.cc

#include <stdint.h>

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/css/css_parser_mode.h"
#include "mitto/css/style_rule.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/css/style_sheet_text.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::unique_ptr<StyleSheetRules> ParseSheet(std::u16string_view text) {
  return ParseStyleSheet(text, MakeTestParserContext());
}

void ExpectRules(std::u16string_view sheet, std::u16string_view rules) {
  SCOPED_TRACE(sheet);
  EXPECT_EQ(rules, StyleSheetText(*ParseSheet(sheet)));
}

void ExpectNoRule(std::u16string_view sheet) {
  ExpectRules(sheet, u"");
}

// The text of a rule that is serialized as it was written.
void ExpectSame(std::u16string_view rule) {
  ExpectRules(rule, rule);
}

TEST(CssParserImplTest, DirectNesting) {
  ExpectRules(
      u".element { float: left; &.other { float: right; clear: both; }}",
      u".element { float: left; &.other { float: right; clear: both; } }");
}

TEST(CssParserImplTest, RuleNotStartingWithAmpersand) {
  ExpectRules(u".element { float: left;  .outer & { float: right; }}",
              u".element { float: left; .outer & { float: right; } }");
}

TEST(CssParserImplTest, ImplicitDescendantSelectors) {
  ExpectRules(
      u".element { float: left; .outer, .outer2 { float: right; }}",
      u".element { float: left; & .outer, & .outer2 { float: right; } }");
}

TEST(CssParserImplTest, NestedRelativeSelector) {
  ExpectRules(u".element { float: left; > .inner { float: right; }}",
              u".element { float: left; & > .inner { float: right; } }");
}

TEST(CssParserImplTest, NestingAtTopLevelIsLegalThoughIsMatchesNothing) {
  ExpectSame(u"&.element { float: left; }");
}

TEST(CssParserImplTest, ErrorRecoveryEatsOnlyFirstDeclaration) {
  // Note the colon after the opening bracket.
  ExpectRules(
      uR"CSS(
    .element {:
      float: left;
      clear: both;
      visibility: hidden;
    }
    )CSS",
      u".element { clear: both; visibility: hidden; }");
}

TEST(CssParserImplTest, NestedEmptySelectorCrash) {
  // We only really care that it doesn't crash.
  ExpectRules(u"y{ :is() {} }", u"y { & :is() { } }");
}

TEST(CssParserImplTest, NestedRulesInsideMediaQueries) {
  // Implicit CSSNestedDeclarations rule around the properties.
  ExpectRules(
      uR"CSS(
    .element {
      float: left;
      @media (width < 1000px) {
        float: right;
        clear: both;
        & + #foo { clear: left; }
      }
    }
    )CSS",
      u".element { float: left; @media (width < 1000px) { "
      u"{ float: right; clear: both; } & + #foo { clear: left; } } }");
}

TEST(CssParserImplTest, InvalidLayerRules) {
  // At most one layer name in an @layer block rule
  ExpectNoRule(u"@layer foo, bar { }");

  // Layers must be named in an @layer statement rule
  ExpectNoRule(u"@layer ;");
  ExpectNoRule(u"@layer foo, , bar;");

  // Invalid layer names
  ExpectNoRule(u"@layer foo.bar. { }");
  ExpectNoRule(u"@layer foo.bar.;");
  ExpectNoRule(u"@layer .foo.bar { }");
  ExpectNoRule(u"@layer .foo.bar;");
  ExpectNoRule(u"@layer foo. bar { }");
  ExpectNoRule(u"@layer foo. bar;");
  ExpectNoRule(u"@layer foo bar { }");
  ExpectNoRule(u"@layer foo bar;");
  ExpectNoRule(u"@layer foo/bar { }");
  ExpectNoRule(u"@layer foo/bar;");
}

TEST(CssParserImplTest, ValidLayerBlockRule) {
  ExpectSame(u"@layer foo { }");
  ExpectSame(u"@layer { }");
  ExpectSame(u"@layer foo.bar { }");
}

TEST(CssParserImplTest, ValidLayerStatementRule) {
  ExpectSame(u"@layer foo;");
  ExpectSame(u"@layer foo, bar;");
  ExpectSame(u"@layer foo, bar.baz;");
}

TEST(CssParserImplTest, NestedLayerRules) {
  // Block rule as a child rule.
  ExpectSame(u"@layer foo { @layer bar { } }");
  // Statement rule as a child rule.
  ExpectSame(u"@layer foo { @layer bar, baz; }");
  // Nested in an unnamed layer.
  ExpectSame(u"@layer { @layer foo; @layer bar { } }");
}

const StyleRuleImport* OnlyImport(const StyleSheetRules& rules) {
  return rules.import_rules.size() == 1 ? rules.import_rules.front().get()
                                        : nullptr;
}

TEST(CssParserImplTest, LayeredImportRules) {
  ExpectRules(u"@import url(foo.css) layer;",
              u"@import url(\"foo.css\") layer;");
  ExpectRules(u"@import url(foo.css) layer(bar);",
              u"@import url(\"foo.css\") layer(bar);");
  ExpectRules(u"@import url(foo.css) layer(bar.baz);",
              u"@import url(\"foo.css\") layer(bar.baz);");
}

TEST(CssParserImplTest, LayeredImportRulesInvalid) {
  // Invalid layer declarations in @import rules should not make the entire rule
  // invalid. They should be parsed as <general-enclosed> and have no effect.
  for (const char16_t* sheet : {u"@import url(foo.css) layer();",
                                u"@import url(foo.css) layer(bar, baz);",
                                u"@import url(foo.css) layer(bar.baz.);"}) {
    SCOPED_TRACE(std::u16string_view(sheet));
    const std::unique_ptr<StyleSheetRules> rules = ParseSheet(sheet);
    const StyleRuleImport* const import = OnlyImport(*rules);
    ASSERT_TRUE(import);
    EXPECT_TRUE(import->LayerName().empty());
  }
}

TEST(CssParserImplTest, ImportRulesWithSupports) {
  struct Case {
    const char16_t* sheet;
    bool is_supported;
  };
  for (const Case& test : std::to_array<Case>(
           {{u"@import url(foo.css) layer(bar.baz) supports(display: block);",
             true},
            {u"@import url(foo.css) supports(display: block);", true},
            {u"@import url(foo.css)   supports((display: block) and "
             u"(color: green));",
             true},
            {u"@import url(foo.css) supports((foo: bar) and (clear: both));",
             false}})) {
    SCOPED_TRACE(std::u16string_view(test.sheet));
    const std::unique_ptr<StyleSheetRules> rules = ParseSheet(test.sheet);
    const StyleRuleImport* const import = OnlyImport(*rules);
    ASSERT_TRUE(import);
    EXPECT_EQ(test.is_supported, import->IsSupported());
  }

  ExpectNoRule(u"@import url(foo.css) supports());");
  ExpectRules(u"@import url(foo.css) supports(clear: both) (width >= 0px);",
              u"@import url(\"foo.css\") supports(clear: both) "
              u"(width >= 0px);");
}

// Without the feature, supports() is a media query that does not parse, and
// the rule stays, as any import with such a query does.
TEST(CssParserImplTest, ImportRulesWithoutSupports) {
  const std::unique_ptr<StyleSheetRules> rules =
      ParseStyleSheet(u"@import url(a.css) supports(foo: bar);",
                      MakeTestParserContext(CssParserMode::kHtmlStandardMode,
                                            "CSSSupportsForImportRules"));
  const StyleRuleImport* const import = OnlyImport(*rules);
  ASSERT_TRUE(import);
  EXPECT_FALSE(import->SupportsText());
}

TEST(CssParserImplTest, LayeredImportRulesMultipleLayers) {
  // If an @import rule has more than one layer keyword/function, only the first
  // one is parsed as layer, and the remaining ones are parsed as
  // <general-enclosed> and hence have no effect.
  ExpectRules(u"@import url(foo.css) layer layer;",
              u"@import url(\"foo.css\") layer not all;");
  ExpectRules(u"@import url(foo.css) layer(bar) layer;",
              u"@import url(\"foo.css\") layer(bar) not all;");
  const std::unique_ptr<StyleSheetRules> rules =
      ParseSheet(u"@import url(foo.css) layer layer(bar);");
  const StyleRuleImport* const import = OnlyImport(*rules);
  ASSERT_TRUE(import);
  ASSERT_EQ(import->LayerName().size(), 1u);
  EXPECT_EQ(import->LayerName().front(), u"");
}

TEST(CssParserImplTest, CorrectAtRuleOrderingWithLayers) {
  const std::unique_ptr<StyleSheetRules> rules = ParseSheet(
      uR"CSS(
    @layer foo;
    @import url(bar.css) layer(bar);
    @namespace url(http://www.w3.org/1999/xhtml);
    @layer baz;
    @layer qux { }
  )CSS");

  // All rules should parse successfully.
  EXPECT_EQ(1u, rules->pre_import_layer_statements.size());
  EXPECT_EQ(1u, rules->import_rules.size());
  EXPECT_EQ(1u, rules->namespace_rules.size());
  EXPECT_EQ(2u, rules->child_rules.size());
}

TEST(CssParserImplTest, EmptyLayerStatementsAtWrongPositions) {
  {
    // @layer interleaving with @import rules
    const std::unique_ptr<StyleSheetRules> rules = ParseSheet(
        uR"CSS(
      @layer foo;
      @import url(bar.css) layer(bar);
      @layer baz;
      @import url(qux.css);
    )CSS");
    EXPECT_EQ(1u, rules->pre_import_layer_statements.size());
    EXPECT_EQ(1u, rules->child_rules.size());

    // After parsing @layer baz, @import rules are no longer allowed, so the
    // second @import rule should be ignored.
    const StyleRuleImport* const import = OnlyImport(*rules);
    ASSERT_TRUE(import);
    EXPECT_FALSE(import->LayerName().empty());
  }

  {
    // @layer between @import and @namespace rules
    const std::unique_ptr<StyleSheetRules> rules = ParseSheet(
        uR"CSS(
      @layer foo;
      @import url(bar.css) layer(bar);
      @layer baz;
      @namespace url(http://www.w3.org/1999/xhtml);
    )CSS");
    EXPECT_EQ(1u, rules->pre_import_layer_statements.size());
    EXPECT_EQ(1u, rules->import_rules.size());
    EXPECT_EQ(1u, rules->child_rules.size());

    // After parsing @layer baz, @namespace rules are no longer allowed.
    EXPECT_EQ(0u, rules->namespace_rules.size());
  }
}

TEST(CssParserImplTest, EmptyLayerStatementAfterRegularRule) {
  // Empty @layer statements after regular rules are parsed as regular rules.
  const std::unique_ptr<StyleSheetRules> rules = ParseSheet(
      uR"CSS(
    .element { float: left; }
    @layer foo, bar;
  )CSS");
  EXPECT_EQ(0u, rules->pre_import_layer_statements.size());
  ASSERT_EQ(2u, rules->child_rules.size());
  EXPECT_TRUE(StyleRule::Is(*rules->child_rules[0]));
  EXPECT_TRUE(StyleRuleLayerStatement::Is(*rules->child_rules[1]));
}

// Blink's own give what is left of the stream.
TEST(CssParserImplTest, FontPaletteValuesWithoutDashedName) {
  ExpectNoRule(u"@font-palette-values foo;");
  ExpectNoRule(u"@font-palette-values foo { }");
  ExpectNoRule(u"@font-palette-values foo.bar { }");
  ExpectNoRule(u"@font-palette-values { }");
}

TEST(CssParserImplTest, FontPaletteValuesBasicRuleParsing) {
  ExpectSame(
      u"@font-palette-values --myTestPalette { font-family: testFamily; "
      u"base-palette: 0; override-colors: 0 red, 1 blue; }");
}

TEST(CssParserImplTest, FontPaletteValuesMultipleFamiliesParsing) {
  ExpectSame(
      u"@font-palette-values --myTestPalette { font-family: testFamily1, "
      u"testFamily2; base-palette: 0; }");
}

// The font-family of @font-palette-values holds no generic families:
// https://drafts.csswg.org/css-fonts/#descdef-font-palette-values-font-family
TEST(CssParserImplTest, FontPaletteValuesGenericFamiliesNotParsing) {
  ExpectRules(
      u"@font-palette-values --myTestPalette { font-family: testFamily1, "
      u"testFamily2, serif; base-palette: 0; }",
      u"@font-palette-values --myTestPalette { base-palette: 0; }");
}

TEST(CssParserImplTest, FontFeatureValuesRuleParsing) {
  const std::unique_ptr<StyleSheetRules> sheet = ParseSheet(
      u"@font-feature-values fontFam1, fontFam2 { @styleset { curly: 4 3 2 1; "
      u"wavy: 2; cool: 3; } @swash { thrown: 1; } @styleset { yo: 1; } }");
  ASSERT_EQ(1u, sheet->child_rules.size());
  const auto* const rule =
      DynamicTo<StyleRuleFontFeatureValues>(sheet->child_rules[0].get());
  ASSERT_TRUE(rule);
  EXPECT_EQ((std::vector<std::u16string>{u"fontFam1", u"fontFam2"}),
            rule->Families());
  const CssFontFeatureAliases& styleset =
      rule->Aliases(CssFontFeatureType::kStyleset);
  ASSERT_EQ(4u, styleset.size());
  ASSERT_TRUE(styleset.Find(u"curly"));
  EXPECT_EQ((std::vector<uint32_t>{4, 3, 2, 1}), *styleset.Find(u"curly"));
  EXPECT_TRUE(styleset.Find(u"cool"));
  EXPECT_TRUE(styleset.Find(u"yo"));
}

TEST(CssParserImplTest, CssFunction) {
  const std::unique_ptr<StyleSheetRules> sheet = ParseSheet(
      u"@function --foo() returns <color> { --local: green; result: red; }");
  ASSERT_EQ(1u, sheet->child_rules.size());
  const auto* const rule =
      DynamicTo<StyleRuleFunction>(sheet->child_rules[0].get());
  ASSERT_TRUE(rule);
  ASSERT_EQ(1u, rule->ChildRules().size());
  const auto* const declarations =
      DynamicTo<StyleRuleFunctionDeclarations>(rule->ChildRules()[0].get());
  ASSERT_TRUE(declarations);
  EXPECT_EQ(u"--local: green; result: red;",
            DeclarationsText(declarations->Descriptors()));
}

TEST(CssParserImplTest, CustomPropertyAmbiguityTopLevel) {
  // "If nested is false, consume a block from input, and return nothing."
  ExpectRules(u"--x:hover { } .a { float: left; }", u".a { float: left; }");
}

TEST(CssParserImplTest, CustomPropertyAmbiguityNested) {
  // "If nested is true, consume the remnants of a bad declaration from input,
  //  with nested set to true, and return nothing." These go to the next
  // semicolon.
  ExpectRules(u".a { --x:hover { } !foo; clear: both; }",
              u".a { clear: both; }");
}

// https://drafts.csswg.org/css-syntax/#invalid-rule-error
TEST(CssParserImplTest, InvalidRuleError) {
  ExpectRules(u"<<::any-invalid-selector::>> { } .a { float: left; }",
              u".a { float: left; }");
  // In a rule, the declaration after it counts.
  ExpectRules(u".a { <<::any-invalid-selector::>> { } float: left; }",
              u".a { float: left; }");
}

TEST(CssParserImplTest, UnexpectedTokenInVar_IdentFunctionDisabled) {
  // Don't crash:
  ParseSheet(u".a { float: var(42); }");
  ParseSheet(u".a { float: var(ident('thing')); }");
}

}  // namespace

}  // namespace mitto
