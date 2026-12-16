// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of how a property's name and value are parsed, which are Blink's
// of CSSPropertyParser, CSSParserFastPaths and the names of properties, and of
// what a declaration takes besides its property's own values.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_property_parser_test.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_fast_paths_test.cc
// Upstream: third_party/blink/renderer/core/css/css_property_name_test.cc
// Upstream: third_party/blink/renderer/core/css/css_property_names_test.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_property_test.cc

#include "mitto/css/css_property_parser.h"

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_grid_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_fast_paths.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_repeat_style_value.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::u16string SetText(std::u16string_view declarations) {
  return ParseTestDeclarations(declarations)
      ->AsText(MakeTestParserContext()->features());
}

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

TEST(CssPropertyNameTest, From) {
  const bindings::RuntimeFeatureSet features =
      bindings::RuntimeFeatureSet::Stable();
  const std::optional<CssPropertyName> standard =
      CssPropertyName::From(u"font-size", features);
  ASSERT_TRUE(standard.has_value());
  EXPECT_TRUE(*standard == CssPropertyName(CssPropertyId::kFontSize));
  EXPECT_EQ(CssPropertyId::kFontSize, standard->id());
  EXPECT_FALSE(standard->IsCustomProperty());
  EXPECT_EQ(u"font-size", standard->ToString());

  const std::optional<CssPropertyName> custom =
      CssPropertyName::From(u"--x", features);
  ASSERT_TRUE(custom.has_value());
  EXPECT_TRUE(*custom == CssPropertyName(u"--x"));
  EXPECT_EQ(CssPropertyId::kVariable, custom->id());
  EXPECT_TRUE(custom->IsCustomProperty());
  EXPECT_EQ(u"--x", custom->ToString());

  EXPECT_FALSE(*custom == CssPropertyName(u"--y"));
  EXPECT_FALSE(*standard == CssPropertyName(CssPropertyId::kColor));
  EXPECT_FALSE(CssPropertyName::From(u"notaproperty", features).has_value());
  EXPECT_FALSE(CssPropertyName::From(u"-not-a-property", features).has_value());
}

TEST(CssPropertyTest, VisitedProperties) {
  const auto context = MakeTestParserContext();
  size_t num_visited = 0;
  for (const CssProperty& property : CssPropertyTable()) {
    if (property.id == CssPropertyId::kInvalid ||
        IsCssPropertyAlias(property.id)) {
      continue;
    }
    SCOPED_TRACE(property.name);
    const bool is_visited = property.Has(CssProperty::kVisited);
    EXPECT_FALSE(is_visited && property.IsWebExposed(context->features()));
    EXPECT_EQ(is_visited, property.unvisited != CssPropertyId::kInvalid);
    if (property.visited == CssPropertyId::kInvalid) {
      continue;
    }
    ++num_visited;
    EXPECT_TRUE(CssProperty::Get(property.visited).Has(CssProperty::kVisited));
    EXPECT_EQ(property.id, CssProperty::Get(property.visited).unvisited);

    // Both take the same values, but for a list of colors, of which the one of
    // a :visited style takes one. The fast path, which makes one color of
    // either, has no part here.
    const auto parse = [&context](CssPropertyId id) {
      CssTokenStream stream(u"red");
      return CssPropertyParser::ParseSingleValue(id, stream, *context);
    };
    scoped_refptr<const CssValue> value = parse(property.id);
    if (property.id == CssPropertyId::kColumnRuleColor) {
      const auto* const list = DynamicTo<CssValueList>(value);
      ASSERT_TRUE(list);
      ASSERT_EQ(1u, list->size());
      value = base::WrapRefCounted(&list->Item(0));
    }
    ASSERT_TRUE(value);
    const scoped_refptr<const CssValue> visited_value = parse(property.visited);
    ASSERT_TRUE(visited_value);
    EXPECT_EQ(*value, *visited_value);
  }
  EXPECT_TRUE(num_visited > 0);
}

TEST(CssPropertyTest, InternalFontSizeDeltaNotWebExposed) {
  EXPECT_FALSE(CssProperty::Get(CssPropertyId::kInternalFontSizeDelta)
                   .IsWebExposed(MakeTestParserContext()->features()));
}

TEST(CssPropertyTest, PairsWithIdenticalValues) {
  const auto context = MakeTestParserContext();
  const scoped_refptr<const CssValue> border_radius =
      ParseTestValue(CssPropertyId::kBorderTopLeftRadius, u"1% 1%", *context);
  const scoped_refptr<const CssValue> perspective_origin =
      ParseTestValue(CssPropertyId::kPerspectiveOrigin, u"1% 1%", *context);
  ASSERT_TRUE(border_radius);
  ASSERT_TRUE(perspective_origin);
  // A radius drops a value that is the same, and an origin keeps it.
  EXPECT_EQ(u"1%", border_radius->CssText());
  EXPECT_EQ(u"1% 1%", perspective_origin->CssText());
  EXPECT_FALSE(*border_radius == *perspective_origin);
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

// The same text as a layer of `background-repeat` and `mask-repeat`.
TEST(CssPropertyParserTest, RepeatStyles) {
  const struct {
    std::u16string_view text;
    std::u16string_view expected;
  } kTestCases[] = {
      {u"repeat-x", u"repeat-x"},
      {u"repeat no-repeat", u"repeat-x"},
      {u"repeat-y", u"repeat-y"},
      {u"no-repeat repeat", u"repeat-y"},
      {u"repeat", u"repeat"},
      {u"repeat repeat", u"repeat"},
      {u"no-repeat", u"no-repeat"},
      {u"no-repeat no-repeat", u"no-repeat"},
      {u"space", u"space"},
      {u"space space", u"space"},
      {u"round", u"round"},
      {u"round round", u"round"},
      {u"round space", u"round space"},
  };
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.text);
    for (const CssPropertyId property :
         {CssPropertyId::kBackgroundRepeat, CssPropertyId::kMaskRepeat}) {
      const scoped_refptr<const CssValue> value =
          ParseTestValue(property, test.text, *context);
      ASSERT_TRUE(value);
      const auto& layers = To<CssValueList>(*value);
      ASSERT_EQ(1u, layers.size());
      EXPECT_EQ(test.expected,
                To<CssRepeatStyleValue>(layers.Item(0)).CssText());
    }
  }
}

TEST(CssPropertyParserTest, RepeatStylesViaShorthands) {
  const struct {
    std::u16string_view text;
    std::u16string_view expected;
  } kTestCases[] = {
      {u"url(foo) repeat no-repeat", u"repeat-x"},
      {u"url(foo) round round", u"round"},
      {u"url(foo) space repeat", u"space repeat"},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.text);
    for (const std::u16string_view property : {u"background: ", u"mask: "}) {
      EXPECT_TRUE(
          SetText(base::StrCat({property, test.text})).contains(test.expected));
    }
  }
}

TEST(CssPropertyParserTest, MaskPositions) {
  EXPECT_EQ(u"mask-position: center center;",
            SetText(u"mask-position: center"));
  EXPECT_EQ(u"mask-position: right top;", SetText(u"mask-position: top right"));
  EXPECT_EQ(u"mask-position: left -13px bottom 10%;",
            SetText(u"mask-position: bottom 10% left -13px"));
}

TEST(CssPropertyParserTest, MaskModes) {
  for (const std::u16string_view text :
       {u"alpha", u"luminance", u"match-source",
        u"alpha, luminance, match-source"}) {
    const scoped_refptr<const CssValue> value = ParseTestValue(
        CssPropertyId::kMaskMode, text, *MakeTestParserContext());
    ASSERT_TRUE(value);
    EXPECT_EQ(text, value->CssText());
  }
}

// What each longhand has from `mask`.
TEST(CssPropertyParserTest, MaskLonghands) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  const struct {
    std::u16string_view mask;
    CssPropertyId property;
    std::u16string_view expected;
  } kTestCases[] = {
      {u"none", CssPropertyId::kMaskRepeat, u"repeat"},
      {u"none, none", CssPropertyId::kMaskRepeat, u"repeat, repeat"},
      {u"repeat-x", CssPropertyId::kMaskRepeat, u"repeat-x"},
      {u"round space", CssPropertyId::kMaskRepeat, u"round space"},
      {u"none", CssPropertyId::kMaskClip, u"border-box"},
      {u"none", CssPropertyId::kMaskComposite, u"add"},
      {u"none", CssPropertyId::kMaskMode, u"match-source"},
      {u"none", CssPropertyId::kMaskOrigin, u"border-box"},
      {u"none", CssPropertyId::kMaskPosition, u"0% 0%"},
      {u"none, none", CssPropertyId::kMaskPosition, u"0% 0%, 0% 0%"},
      {u"top right, bottom left", CssPropertyId::kMaskPosition,
       u"right top, left bottom"},
      {u"top right, none, bottom left", CssPropertyId::kMaskPosition,
       u"right top, 0% 0%, left bottom"},
      {u"none", CssPropertyId::kMaskSize, u"auto"},
      {u"none repeat-y", CssPropertyId::kMask, u"repeat-y"},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.mask);
    const scoped_refptr<const CssPropertyValueSet> set =
        ParseTestDeclarations(base::StrCat({u"mask: ", test.mask}));
    EXPECT_EQ(9u, set->Properties().size());
    EXPECT_EQ(test.expected,
              set->GetPropertyValue(CssPropertyName(test.property),
                                    context->features()));
  }
}

// A repeat() stands for 10,000,000 tracks at most.
size_t NumberOfTracks(const CssValueList& list) {
  size_t number_of_tracks = 0;
  for (const scoped_refptr<const CssValue>& value : list) {
    if (IsA<CssGridLineNamesValue>(*value)) {
      continue;
    }
    if (const auto* repeat =
            DynamicTo<CssGridIntegerRepeatValue>(value.get())) {
      number_of_tracks +=
          repeat->GetRepetitionsIfKnown().value() * NumberOfTracks(*repeat);
      continue;
    }
    ++number_of_tracks;
  }
  return number_of_tracks;
}

TEST(CssPropertyParserTest, GridTrackLimits) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  const struct {
    std::u16string_view text;
    size_t number_of_tracks;
  } kTestCases[] = {
      {u"repeat(999, 20px)", 999},
      {u"repeat(1000000, 10%)", 1000000},
      {u"repeat(1000000, [first] min-content [last])", 1000000},
      {u"repeat(1000001, auto)", 1000001},
      {u"repeat(400000, 2em minmax(10px, max-content) 0.5fr)", 1200000},
      {u"repeat(600000, [first] 3vh 10% 2fr [nav] 10px auto 1fr 6em [last])",
       4200000},
      {u"repeat(100000000000000000000, 10% 1fr)", 10000000},
      {u"repeat(100000000000000000000, 10% 5em 1fr auto auto 15px "
       u"min-content)",
       9999997},
  };
  for (const auto& test : kTestCases) {
    SCOPED_TRACE(test.text);
    for (const CssPropertyId property : {CssPropertyId::kGridTemplateColumns,
                                         CssPropertyId::kGridTemplateRows}) {
      const scoped_refptr<const CssValue> value =
          ParseTestValue(property, test.text, *context);
      const auto* list = DynamicTo<CssValueList>(value.get());
      ASSERT_TRUE(list);
      EXPECT_EQ(test.number_of_tracks, NumberOfTracks(*list));
    }
  }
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
