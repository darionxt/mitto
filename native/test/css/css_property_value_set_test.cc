// Copyright 2014 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of CssPropertyValueSet, which are Blink's of CSSPropertyValueSet
// with declarations of properties whose values are parsed here already, and of
// the order of a set's declarations, which Blink has none of. Left out: those
// of how a shorthand is written and of RemoveEquivalentProperties(), which
// editing alone calls.
//
// Upstream: third_party/blink/renderer/core/css/css_property_value_set_test.cc

#include "mitto/css/css_property_value_set.h"

#include <string>
#include <string_view>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using SetResult = MutableCssPropertyValueSet::SetResult;

std::u16string ValueText(const CssPropertyValueSet& set, CssPropertyId id) {
  const CssValue* const value = set.GetPropertyCssValue(CssPropertyName(id));
  return value ? value->CssText() : u"";
}

std::u16string ValueText(const CssPropertyValueSet& set,
                         const char16_t* custom_property) {
  const CssValue* const value =
      set.GetPropertyCssValue(CssPropertyName(std::u16string(custom_property)));
  return value ? value->CssText() : u"";
}

TEST(CssPropertyValueSetTest, MergeAndOverrideOnConflictCustomProperty) {
  const scoped_refptr<MutableCssPropertyValueSet> set0 =
      ParseTestDeclarations(u"float: left; --x:foo; --y:foo;")->MutableCopy();
  const scoped_refptr<const CssPropertyValueSet> set1 =
      ParseTestDeclarations(u"float: right; --x:bar; --y:bar;");

  EXPECT_EQ(3u, set0->size());
  EXPECT_EQ(u"left", ValueText(*set0, CssPropertyId::kFloat));
  EXPECT_EQ(u"foo", ValueText(*set0, u"--x"));
  EXPECT_EQ(u"foo", ValueText(*set0, u"--y"));
  EXPECT_EQ(3u, set1->size());
  EXPECT_EQ(u"right", ValueText(*set1, CssPropertyId::kFloat));
  EXPECT_EQ(u"bar", ValueText(*set1, u"--x"));
  EXPECT_EQ(u"bar", ValueText(*set1, u"--y"));

  set0->MergeAndOverrideOnConflict(*set1);

  EXPECT_EQ(3u, set0->size());
  EXPECT_EQ(u"right", ValueText(*set0, CssPropertyId::kFloat));
  EXPECT_EQ(u"bar", ValueText(*set0, u"--x"));
  EXPECT_EQ(u"bar", ValueText(*set0, u"--y"));
  EXPECT_EQ(3u, set1->size());
  EXPECT_EQ(u"right", ValueText(*set1, CssPropertyId::kFloat));
  EXPECT_EQ(u"bar", ValueText(*set1, u"--x"));
  EXPECT_EQ(u"bar", ValueText(*set1, u"--y"));
}

TEST(CssPropertyValueSetTest, SetPropertyReturnValue) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  const auto properties = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kHtmlStandardMode);
  const auto set = [&](CssPropertyId id, std::u16string_view value) {
    return ParseCssValue(*properties, id, value, /*important=*/false, *context);
  };
  EXPECT_EQ(SetResult::kChangedPropertySet,
            set(CssPropertyId::kFloat, u"left"));
  EXPECT_EQ(SetResult::kUnchanged, set(CssPropertyId::kFloat, u"left"));
  EXPECT_EQ(SetResult::kChangedPropertySet,
            set(CssPropertyId::kClear, u"both"));
  EXPECT_EQ(SetResult::kModifiedExisting, set(CssPropertyId::kFloat, u"right"));
  EXPECT_EQ(SetResult::kParseError, set(CssPropertyId::kFloat, u"up"));
  EXPECT_EQ(SetResult::kParseError,
            set(CssPropertyId::kFloat, u"left !important"));
  EXPECT_EQ(u"right", ValueText(*properties, CssPropertyId::kFloat));
}

TEST(CssPropertyValueSetTest, SetCustomPropertyReturnValue) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  const auto properties = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kHtmlStandardMode);
  const auto set = [&](std::u16string_view name, std::u16string_view value) {
    return ParseCssValueForCustomProperty(*properties, name, value,
                                          /*important=*/false, *context,
                                          /*is_animation_tainted=*/false);
  };
  EXPECT_EQ(SetResult::kChangedPropertySet, set(u"--my-property", u"red"));
  // Custom property values are compared by value, so we get a kUnchanged
  // return value here.
  EXPECT_EQ(SetResult::kUnchanged, set(u"--my-property", u"red"));
  EXPECT_EQ(SetResult::kChangedPropertySet, set(u"--your-property", u"white"));
  EXPECT_EQ(SetResult::kModifiedExisting, set(u"--my-property", u"green"));
}

// Not a test of Blink's. As in Chrome 157, whose style.setProperty() then
// leaves the style attribute as it was, with the float that is gone from style.
TEST(CssPropertyValueSetTest, SameAllIsUnchangedThoughItRemoves) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  const scoped_refptr<MutableCssPropertyValueSet> set =
      ParseTestDeclarations(u"all: unset; float: left")->MutableCopy();
  EXPECT_EQ(SetResult::kUnchanged,
            ParseCssValue(*set, CssPropertyId::kAll, u"unset",
                          /*important=*/false, *context));
  EXPECT_EQ(u"all: unset;", DeclarationsText(*set));
}

// Not a test of Blink's. A keyword after white space is none here, where
// nothing skips it first: Chrome 157 gives "INHERIT" for
// style.setProperty("--x", " INHERIT"), and "inherit" without the space or in a
// style attribute.
TEST(CssPropertyValueSetTest, CustomPropertyKeywordAfterWhiteSpace) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  const auto set = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kHtmlStandardMode);
  const auto is_keyword = [&](std::u16string_view value) {
    ParseCssValueForCustomProperty(*set, u"--x", value, /*important=*/false,
                                   *context, /*is_animation_tainted=*/false);
    return set->Properties().front().Value().IsCssWideKeyword();
  };
  EXPECT_FALSE(is_keyword(u" INHERIT"));
  EXPECT_TRUE(is_keyword(u"INHERIT"));
  EXPECT_EQ(u"--x: inherit;",
            DeclarationsText(*ParseTestDeclarations(u"--x: INHERIT")));
}

// Not a test of Blink's. A property for user agent sheets alone is not one that
// `all` sets.
TEST(CssPropertyValueSetTest, AllKeepsInternalProperties) {
  const scoped_refptr<const CssParserContext> context =
      MakeTestParserContext(CssParserMode::kUaSheetMode);
  const auto properties = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kUaSheetMode);
  const auto set = [&](CssPropertyId id, std::u16string_view value) {
    return ParseCssValue(*properties, id, value, /*important=*/false, *context);
  };
  set(CssPropertyId::kInternalFontSizeDelta, u"initial");
  set(CssPropertyId::kFloat, u"left");
  EXPECT_EQ(2u, properties->size());
  set(CssPropertyId::kAll, u"unset");
  EXPECT_EQ(2u, properties->size());
  EXPECT_TRUE(properties->HasProperty(CssPropertyId::kInternalFontSizeDelta));
  EXPECT_FALSE(properties->HasProperty(CssPropertyId::kFloat));
}

TEST(CssPropertyValueSetTest, RemoveAllProperty) {
  const scoped_refptr<MutableCssPropertyValueSet> set =
      ParseTestDeclarations(u"--x: 1; all: revert; float: left")->MutableCopy();
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  ASSERT_TRUE(set->HasProperty(CssPropertyId::kAll));
  ASSERT_TRUE(set->HasAllProperty());
  EXPECT_TRUE(set->RemoveProperty(CssPropertyName(CssPropertyId::kAll),
                                  context->features()));
  EXPECT_FALSE(set->HasProperty(CssPropertyId::kAll));
  EXPECT_FALSE(set->HasAllProperty());
  // What `all` affects goes with it, even a declaration after it.
  EXPECT_EQ(u"--x: 1;", DeclarationsText(*set));
}

TEST(CssPropertyValueSetTest, DeclarationOrder) {
  const struct {
    CssParserMode mode;
    std::u16string_view text;
    std::u16string_view expected;
  } cases[] = {
      // The last declaration of a property wins, in its own place.
      {CssParserMode::kHtmlStandardMode,
       u"float: left; clear: both; direction: rtl; float: right",
       u"clear: both; direction: rtl; float: right;"},
      // But an important one wins over any that is not.
      {CssParserMode::kHtmlStandardMode,
       u"float: left !important; clear: both; direction: rtl; float: right",
       u"clear: both; direction: rtl; float: left !important;"},
      // Three declarations have the important ones at the end.
      {CssParserMode::kHtmlStandardMode,
       u"float: left !important; clear: both; direction: rtl",
       u"clear: both; direction: rtl; float: left !important;"},
      // Two of different properties keep their order outside quirks mode, as
      // Blink has nothing to sort out there.
      {CssParserMode::kHtmlStandardMode, u"float: left !important; clear: both",
       u"float: left !important; clear: both;"},
      {CssParserMode::kHtmlQuirksMode, u"float: left !important; clear: both",
       u"clear: both; float: left !important;"},
      {CssParserMode::kHtmlStandardMode,
       u"float: left !important; float: right", u"float: left !important;"},
      {CssParserMode::kHtmlStandardMode, u"--a: 1; --b: 2; --a: 3",
       u"--b: 2; --a: 3;"},
  };
  for (const auto& test : cases) {
    SCOPED_TRACE(test.text);
    EXPECT_EQ(test.expected,
              DeclarationsText(*ParseTestDeclarations(test.text, test.mode)));
  }
}

// Blink has no test of a write to an @font-face rule's declarations; Chrome 157
// gave these.
TEST(CssPropertyValueSetTest, WritesToFontFaceDeclarations) {
  const auto set = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kCssFontFaceRuleMode);
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  const auto write = [&](CssPropertyId id, std::u16string_view value) {
    return ParseCssValue(*set, id, value, /*important=*/false, *context);
  };
  // A descriptor's grammar, which a property of the name need not share.
  EXPECT_EQ(SetResult::kChangedPropertySet,
            write(CssPropertyId::kFontWeight, u"100 900"));
  EXPECT_EQ(SetResult::kChangedPropertySet,
            write(CssPropertyId::kFontFamily, u"a"));
  EXPECT_EQ(SetResult::kParseError, write(CssPropertyId::kFontFamily, u"a, b"));
  EXPECT_EQ(SetResult::kParseError,
            write(CssPropertyId::kFontWeight, u"100 900 1"));
  // A property that is no descriptor takes a keyword alone, of those that the
  // fast path takes.
  EXPECT_EQ(SetResult::kChangedPropertySet,
            write(CssPropertyId::kColor, u"red"));
  EXPECT_EQ(SetResult::kChangedPropertySet,
            write(CssPropertyId::kFloat, u"left"));
  EXPECT_EQ(SetResult::kChangedPropertySet,
            write(CssPropertyId::kWidth, u"inherit"));
  EXPECT_EQ(SetResult::kParseError, write(CssPropertyId::kColor, u" red"));
  EXPECT_EQ(SetResult::kParseError,
            write(CssPropertyId::kMarginLeft, u"calc(1px)"));
  EXPECT_EQ(
      u"font-weight: 100 900; font-family: a; color: red; float: left; "
      u"width: inherit;",
      set->AsText(context->features()));
}

}  // namespace

}  // namespace mitto
