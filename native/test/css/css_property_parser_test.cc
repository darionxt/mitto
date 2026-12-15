// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of how a property's name and value are parsed, which are Blink's
// of CSSPropertyParser, CSSParserFastPaths and the names of properties, for the
// properties whose values are parsed here already, and of what a declaration
// takes besides its property's own values.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_property_parser_test.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_fast_paths_test.cc
// Upstream: third_party/blink/renderer/core/css/css_property_names_test.cc

#include "mitto/css/css_property_parser.h"

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_fast_paths.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// The keyword that `text` is as the value of `property`, or kInvalid.
CssValueId KeywordValue(CssPropertyId property,
                        std::u16string_view text,
                        const CssParserContext& context) {
  const scoped_refptr<const CssValue> value =
      ParseTestValue(property, text, context);
  if (const auto* keyword = DynamicTo<CssIdentifierValue>(value)) {
    return keyword->value_id();
  }
  if (const auto* keyword = DynamicTo<CssWideKeywordValue>(value)) {
    return keyword->value_id();
  }
  EXPECT_FALSE(value);
  return CssValueId::kInvalid;
}

TEST(CssPropertyNamesTest, WebkitMaskSize) {
  const CssPropertyId property_id = UnresolvedCssPropertyId(
      u"-webkit-mask-size", MakeTestParserContext()->features());
  EXPECT_EQ(CssPropertyId::kAliasWebkitMaskSize, property_id);
  EXPECT_TRUE(IsCssPropertyAlias(property_id));
  EXPECT_EQ(CssPropertyId::kMaskSize, ResolveCssPropertyId(property_id));
}

TEST(CssPropertyNamesTest, WebkitMask) {
  EXPECT_EQ(CssPropertyId::kAliasWebkitMask,
            UnresolvedCssPropertyId(u"-webkit-mask",
                                    MakeTestParserContext()->features()));
}

TEST(CssParserFastPathsTest, ParseKeyword) {
  const auto context = MakeTestParserContext();
  EXPECT_EQ(CssValueId::kLeft,
            KeywordValue(CssPropertyId::kFloat, u"left", *context));
  EXPECT_EQ(CssValueId::kInvalid,
            KeywordValue(CssPropertyId::kFloat, u"foo", *context));
}

TEST(CssParserFastPathsTest, ParseCssWideKeywords) {
  const auto context = MakeTestParserContext();
  EXPECT_FALSE(IsHandledByKeywordFastPath(CssPropertyId::kMarginTop));
  EXPECT_TRUE(IsHandledByKeywordFastPath(CssPropertyId::kDirection));
  for (const CssPropertyId property :
       {CssPropertyId::kMarginTop, CssPropertyId::kDirection}) {
    EXPECT_EQ(CssValueId::kInherit,
              KeywordValue(property, u"inherit", *context));
    EXPECT_EQ(CssValueId::kInherit,
              KeywordValue(property, u"InHeriT", *context));
    EXPECT_EQ(CssValueId::kInitial,
              KeywordValue(property, u"initial", *context));
    EXPECT_EQ(CssValueId::kInitial,
              KeywordValue(property, u"IniTiaL", *context));
    EXPECT_EQ(CssValueId::kUnset, KeywordValue(property, u"unset", *context));
    EXPECT_EQ(CssValueId::kUnset, KeywordValue(property, u"unsEt", *context));
    EXPECT_EQ(CssValueId::kRevert, KeywordValue(property, u"revert", *context));
    EXPECT_EQ(CssValueId::kRevertLayer,
              KeywordValue(property, u"revert-layer", *context));
    EXPECT_EQ(CssValueId::kInvalid,
              KeywordValue(property, u"inherit inherit", *context));
  }
}

TEST(CssParserFastPathsTest, ParseRevertRule) {
  const auto enabled = MakeTestParserContext();
  const auto disabled =
      MakeTestParserContext(CssParserMode::kHtmlStandardMode, "CSSRevertRule");
  for (const CssPropertyId property :
       {CssPropertyId::kMarginTop, CssPropertyId::kDirection}) {
    EXPECT_EQ(CssValueId::kRevertRule,
              KeywordValue(property, u"revert-rule", *enabled));
    EXPECT_EQ(CssValueId::kInvalid,
              KeywordValue(property, u"revert-rule", *disabled));
  }
}

TEST(CssParserFastPathsTest, IsValidKeywordPropertyAndValueOverflowClip) {
  EXPECT_TRUE(IsValidKeywordPropertyAndValue(
      CssPropertyId::kOverflowX, CssValueId::kClip, *MakeTestParserContext()));
}

TEST(CssParserFastPathsTest, TextDecorationSkipInkAll) {
  const auto context = MakeTestParserContext();
  const auto parse = [&](std::u16string_view text) {
    return KeywordValue(CssPropertyId::kTextDecorationSkipInk, text, *context);
  };
  EXPECT_EQ(CssValueId::kAll, parse(u"all"));
  EXPECT_EQ(CssValueId::kAuto, parse(u"auto"));
  EXPECT_EQ(CssValueId::kNone, parse(u"none"));
  EXPECT_EQ(CssValueId::kInvalid, parse(u"invalid"));
}

TEST(CssPropertyParserTest, ParseRevert) {
  const std::u16string string = u" revert";
  CssTokenStream stream(string);
  const scoped_refptr<const CssValue> value =
      CssPropertyParser::ParseSingleValue(CssPropertyId::kMarginLeft, stream,
                                          *MakeTestParserContext());
  ASSERT_TRUE(value);
  EXPECT_EQ(u"revert", value->CssText());
}

TEST(CssPropertyParserTest, ParseRevertLayer) {
  const std::u16string string = u" revert-layer";
  CssTokenStream stream(string);
  const scoped_refptr<const CssValue> value =
      CssPropertyParser::ParseSingleValue(CssPropertyId::kMarginLeft, stream,
                                          *MakeTestParserContext());
  ASSERT_TRUE(value);
  EXPECT_EQ(u"revert-layer", value->CssText());
}

TEST(CssPropertyParserTest, UaAutoBaseSerialization) {
  const scoped_refptr<const CssPropertyValueSet> set = ParseTestDeclarations(
      u"color:-internal-auto-base(red, blue)", CssParserMode::kUaSheetMode);
  const CssValue* const value =
      set->GetPropertyCssValue(CssPropertyName(CssPropertyId::kColor));
  ASSERT_TRUE(value);
  EXPECT_EQ(u"-internal-auto-base(red, blue)", value->CssText());
}

TEST(CssPropertyParserTest, PropertyAndKeywordLookup) {
  const auto context = MakeTestParserContext();
  const auto lookup = [&](std::u16string_view name) {
    return UnresolvedCssPropertyId(name, context->features());
  };
  const struct {
    std::u16string_view name;
    CssPropertyId property;
  } properties[] = {
      {u"color", CssPropertyId::kColor},
      {u"COLOR", CssPropertyId::kColor},
      {u"Background-Color", CssPropertyId::kBackgroundColor},
      {u"-webkit-Box-ORIENT", CssPropertyId::kWebkitBoxOrient},
      {u"z-index", CssPropertyId::kZIndex},
      {u"--x", CssPropertyId::kVariable},
      {u"colour", CssPropertyId::kInvalid},
      {u"col_or", CssPropertyId::kInvalid},
      {u"col@or", CssPropertyId::kInvalid},
      // Non-ASCII look-alikes, DEL and NUL.
      {u"wİdth", CssPropertyId::kInvalid},
      {u"masK", CssPropertyId::kInvalid},
      {u"coloör", CssPropertyId::kInvalid},
      {u"c\u007Flor", CssPropertyId::kInvalid},
      {u"color\u007F", CssPropertyId::kInvalid},
      {std::u16string_view(u"top\0x", 5), CssPropertyId::kInvalid},
      {std::u16string_view(u"left\0", 5), CssPropertyId::kInvalid},
      {u"", CssPropertyId::kInvalid},
  };
  for (const auto& test : properties) {
    SCOPED_TRACE(test.name);
    EXPECT_EQ(lookup(test.name), test.property);
  }

  const struct {
    std::u16string_view name;
    CssValueId value;
  } keywords[] = {
      {u"block", CssValueId::kBlock},
      {u"BLOCK", CssValueId::kBlock},
      {u"Inline-Block", CssValueId::kInlineBlock},
      {u"-webkit-box", CssValueId::kWebkitBox},
      {u"blok", CssValueId::kInvalid},
      {u"blocK", CssValueId::kInvalid},
      {u"", CssValueId::kInvalid},
  };
  for (const auto& test : keywords) {
    SCOPED_TRACE(test.name);
    EXPECT_EQ(CssValueIdFromName(test.name), test.value);
  }
}

// What a declaration of a style attribute keeps. Blink tests this in Web
// Platform Tests alone.
TEST(CssDeclarationTest, InlineStyle) {
  const struct {
    std::u16string_view text;
    std::u16string_view expected;
  } cases[] = {
      {u"float:left", u"float: left;"},
      {u"FLOAT : LEFT ;;; clear:both", u"float: left; clear: both;"},
      {u"float:left!important", u"float: left !important;"},
      {u"float:left ! /**/ IMPORTANT", u"float: left !important;"},
      {u"float:left !important x", u""},
      {u"float left; clear:both", u"clear: both;"},
      {u"float:{}; clear:both", u"clear: both;"},
      {u"float:left} clear:both; direction:rtl", u"direction: rtl;"},
      {u"@media all {float:left} clear:both", u"clear: both;"},
      {u"unknown:left; clear:both", u"clear: both;"},
      {u"--a:", u"--a: ;"},
      {u"--a: b c ;--A:{x;y}", u"--a: b c; --A: {x;y};"},
      {u"--a: inherit", u"--a: inherit;"},
      {u"--a: b !important", u"--a: b !important;"},
      {u"--a: );clear:both", u"clear: both;"},
      {u"--a: [var(--b c)]; clear:both", u"clear: both;"},
      // Chrome 157 has no inherit(), and gives up on the value within the [].
      {u"--a: [inherit(--b)]; clear:both", u"clear: both;"},
      {u"--a: [{(inherit(--b); x)}]; clear:both", u"clear: both;"},
      {u"float: var(--a) !important", u"float: var(--a) !important;"},
      {u"float: var(a)", u""},
      {u"float: env(safe-area-inset-top, left)",
       u"float: env(safe-area-inset-top, left);"},
      {u"all: unset", u"all: unset;"},
      {u"all: left", u""},
  };
  for (const auto& test : cases) {
    SCOPED_TRACE(test.text);
    EXPECT_EQ(test.expected,
              DeclarationsText(*ParseTestDeclarations(test.text)));
  }
}

// A shorthand takes a CSS-wide keyword or a value with references even before
// its own parser is here, which each of its longhands gets.
TEST(CssDeclarationTest, ShorthandLonghands) {
  const scoped_refptr<const CssPropertyValueSet> wide =
      ParseTestDeclarations(u"margin: inherit");
  EXPECT_EQ(
      u"margin-top: inherit; margin-right: inherit; margin-bottom: inherit; "
      u"margin-left: inherit;",
      DeclarationsText(*wide));
  const scoped_refptr<const CssPropertyValueSet> references =
      ParseTestDeclarations(u"margin: var(--a)");
  EXPECT_EQ(4u, references->size());
  EXPECT_TRUE(references->HasProperty(CssPropertyId::kMarginTop));
  EXPECT_EQ(CssPropertyId::kMargin,
            references->GetPropertyShorthand(CssPropertyId::kMarginTop));
}

}  // namespace

}  // namespace mitto
