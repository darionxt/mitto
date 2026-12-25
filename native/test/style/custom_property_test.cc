// Copyright 2018 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Custom properties that a document registers. Blink's own cases are here,
// without those of animations, and what else Chrome 157 gives.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhands/custom_property_test.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_cascade_test.cc

#include "mitto/style/custom_property.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_uri_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_wide_keyword_value.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_initial_data.h"
#include "mitto/test/style/test_cascade.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// An @property rule, without an initial value for an empty `initial`.
std::string Rule(std::string_view name,
                 std::string_view syntax,
                 std::string_view initial,
                 bool inherits = false) {
  return base::StrCat({"@property ", name, " { syntax: \"", syntax,
                       "\"; inherits: ", inherits ? "true" : "false",
                       initial.empty() ? "" : "; initial-value: ", initial,
                       " }"});
}

std::string Text(const CssValue* value) {
  return value ? base::UTF16ToUTF8(value->CssText()) : std::string(kNoValue);
}

const std::string& Properties() {
  static const base::NoDestructor<std::string> rules(base::StrCat({
      Rule("--x", "<length>", "0px"),
      Rule("--y", "<length>", "13px"),
      Rule("--i", "<length>", "7px", /*inherits=*/true),
      Rule("--number", "<number>", "0"),
      Rule("--integer", "<integer>", "0"),
      Rule("--color", "<color>", "red"),
      Rule("--any", "*", "foo"),
      Rule("--other", "*", "bar"),
      Rule("--none", "*", ""),
  }));
  return *rules;
}

using Expected = std::vector<std::pair<std::string_view, std::string_view>>;

struct Case {
  std::string_view parent;
  std::string_view declarations;
  // The tokens of each property.
  Expected expected;
};

void ExpectValues(const Case& test, const ComputedStyle* root_style) {
  TestCascade parent({.properties = Properties()});
  parent.Add(test.parent);
  parent.Apply();
  const scoped_refptr<const ComputedStyle> parent_style = parent.Style();

  TestCascade cascade({.parent_style = parent_style.get(),
                       .root_style = root_style,
                       .properties = Properties()});
  cascade.Add(test.declarations);
  cascade.Apply();
  for (const auto& [name, value] : test.expected) {
    EXPECT_EQ(cascade.ComputedValue(name), value)
        << test.declarations << " in " << test.parent << ": " << name;
  }
}

}  // namespace

TEST(CustomPropertyTest, IsInherited) {
  TestCascade cascade({.properties = Properties()});
  const auto is_inherited = [&](std::u16string_view name) {
    const StyleResolverState& state = cascade.state();
    return CustomProperty(name, state.Registration(name)).IsInherited();
  };
  EXPECT_TRUE(is_inherited(u"--unregistered"));
  EXPECT_TRUE(is_inherited(u"--i"));
  EXPECT_FALSE(is_inherited(u"--x"));
}

TEST(CustomPropertyTest, Values) {
  const Case kCases[] = {
      // Nothing sets them.
      {"",
       "",
       {{"--x", "0px"},
        {"--y", "13px"},
        {"--i", "7px"},
        {"--any", "foo"},
        {"--none", kNoValue},
        {"--unregistered", kNoValue}}},
      {"", "--z: var(--y)", {{"--z", "13px"}}},
      {"", "--z: var(--any)", {{"--z", "foo"}}},
      {"", "--z: var(--none)", {{"--z", kNoValue}}},
      {"", "--z: var(--none, 1em)", {{"--z", "1em"}}},
      // Computed values, which var() puts in.
      {"", "--x: 1in; --z: var(--x)", {{"--x", "96px"}, {"--z", "96px"}}},
      {"",
       "--x: 1in; --z: var(--x); --y: calc(var(--z) + 1in)",
       {{"--z", "96px"}, {"--y", "192px"}}},
      {"", "--x: 10px; --z: var(--x, foo)", {{"--z", "10px"}}},
      {"", "--x: var(--z, 10px)", {{"--x", "10px"}}},
      {"",
       "--number: calc(24 / 10); --integer: calc(24 / 10)",
       {{"--number", "2.4"}, {"--integer", "2"}}},
      {"", "--any: 1em; --z: var(--any)", {{"--any", "1em"}, {"--z", "1em"}}},
      {"", "font-size: 10px; --x: 10em", {{"--x", "100px"}}},
      {"", "--x: 25px; width: var(--x)", {{"width", "25px"}}},
      // What the syntax does not take, or no value at all.
      {"--y: 1px; --i: 1px",
       "--y: red; --i: red; --z: var(--y)",
       {{"--y", "13px"}, {"--i", "1px"}, {"--z", "13px"}}},
      {"--y: 1px; --i: 1px; --any: a",
       "--y: var(--no); --i: var(--no); --any: var(--no)",
       {{"--y", "13px"}, {"--i", "1px"}, {"--any", kNoValue}}},
      // Inheritance and the keywords.
      {"--x: 15px; --i: 15px; --any: a",
       "",
       {{"--x", "0px"}, {"--i", "15px"}, {"--any", "foo"}}},
      {"--x: 15px; --any: a",
       "--x: inherit; --any: inherit; --z: var(--x)",
       {{"--x", "15px"}, {"--any", "a"}, {"--z", "15px"}}},
      {"--x: 15px; --i: 15px",
       "--x: initial; --i: initial; --any: initial",
       {{"--x", "0px"}, {"--i", "7px"}, {"--any", "foo"}}},
      {"--x: 15px; --i: 15px",
       "--x: unset; --i: unset; --z: var(--x) var(--i)",
       {{"--x", "0px"}, {"--i", "15px"}, {"--z", "0px 15px"}}},
      {"--x: 15px; --i: 15px",
       "--x: var(--no, unset); --i: revert",
       {{"--x", "0px"}, {"--i", "15px"}}},
      {"font-size: 10px; --i: 2em", "font-size: 30px", {{"--i", "20px"}}},
      // Circles.
      {"",
       "--x: var(--y); --y: var(--x); --z: var(--x, 1px)",
       {{"--x", "0px"}, {"--y", "13px"}, {"--z", "0px"}}},
      {"",
       "--any: var(--other); --other: var(--any)",
       {{"--any", kNoValue}, {"--other", kNoValue}}},
      {"", "--x: var(--z); --z: var(--x)", {{"--x", "0px"}, {"--z", kNoValue}}},
      // style() in if() takes the value with the property's syntax.
      {"", "--x: 96px; --z: if(style(--x: 1in): a; else: b)", {{"--z", "a"}}},
      {"",
       "--any: 96px; --z: if(style(--any: 1in): a; else: b)",
       {{"--z", "b"}}},
      {"", "--z: if(style(--y: initial): a; else: b)", {{"--z", "a"}}},
      {"--y: 1px", "--z: if(style(--y: inherit): a; else: b)", {{"--z", "b"}}},
      {"--y: 1px", "--z: if(style(--y: unset): a; else: b)", {{"--z", "a"}}},
      {"--i: 1px", "--z: if(style(--i: unset): a; else: b)", {{"--z", "a"}}},
      {"", "--z: if(style(--none): a; else: b)", {{"--z", "b"}}},
      {"", "--z: if(style(--y): a; else: b)", {{"--z", "a"}}},
  };
  const scoped_refptr<const ComputedStyle> root = TestStyle("font-size: 10px");
  for (const Case& test : kCases) {
    ExpectValues(test, root.get());
  }
}

// A length by the font or the line of the element whose font-size or
// line-height goes by the property.
TEST(CustomPropertyTest, CyclesOfUnits) {
  const Case kCases[] = {
      {"font-size: 20px",
       "font-size: var(--x); --x: 10em; --z: var(--x, 1px)",
       {{"--x", "0px"}, {"--z", "0px"}, {"font-size", "20px"}}},
      {"",
       "line-height: var(--x); --x: 10lh; --z: var(--x, 1px)",
       {{"--x", "0px"}, {"--z", "0px"}}},
      {"", "font-size: var(--x); --x: 10lh", {{"--x", "0px"}}},
      {"", "font-size: var(--x); --x: calc(1px + 1ex)", {{"--x", "0px"}}},
      {"",
       "font-size: var(--x); --x: 25px",
       {{"--x", "25px"}, {"font-size", "25px"}}},
      // Tokens alone mean what they do where they go.
      {"font-size: 20px",
       "font-size: var(--any); --any: 2em",
       {{"--any", "2em"}, {"font-size", "40px"}}},
      {"font-size: 20px",
       "font-size: var(--z); --z: 2em",
       {{"--z", "2em"}, {"font-size", "40px"}}},
      // Blink takes lh for a circle with line-height there all the same.
      {"", "line-height: var(--any); --any: 10lh", {{"--any", kNoValue}}},
  };
  const scoped_refptr<const ComputedStyle> root = TestStyle("font-size: 10px");
  for (const Case& test : kCases) {
    ExpectValues(test, root.get());
  }
  const Case kRem = {"", "font-size: var(--x); --x: 2rem", {{"--x", "20px"}}};
  ExpectValues(kRem, root.get());
  // The root element's own.
  const Case kRootRem = {
      "", "font-size: var(--x); --x: 2rem", {{"--x", "0px"}}};
  ExpectValues(kRootRem, /*root_style=*/nullptr);
}

TEST(CustomPropertyTest, Revert) {
  const auto value_of = [](std::string_view name, std::string_view user) {
    TestCascade parent({.properties = Properties()});
    parent.Add("--x: 1px; --i: 1px");
    parent.Apply();
    const scoped_refptr<const ComputedStyle> style = parent.Style();
    TestCascade cascade(
        {.parent_style = style.get(), .properties = Properties()});
    if (!user.empty()) {
      cascade.Add(name, user, CascadeOrigin::kUser);
    }
    cascade.Add(name, "100px");
    cascade.Add(name, "revert");
    cascade.Apply();
    return cascade.ComputedValue(name);
  };
  EXPECT_EQ(value_of("--x", "20px"), "20px");
  EXPECT_EQ(value_of("--x", ""), "0px");
  EXPECT_EQ(value_of("--i", ""), "1px");
}

// Blink registers a length by the font in an initial value where a function
// around it hides it, and computes it without a font.
TEST(CustomPropertyTest, InitialValueByTheFont) {
  for (const std::string_view unit :
       {"em", "ex", "ch", "ic", "cap", "lh", "rem", "rex", "rch", "ric", "rcap",
        "rlh"}) {
    SCOPED_TRACE(unit);
    const std::string rules = Rule(
        "--c", "<color>",
        base::StrCat({"light-dark(lab(1 calc(1", unit, " / 1px) 2), red)"}));
    TestCascade cascade({.properties = rules});
    cascade.Add("font-size: 10px");
    cascade.Apply();
    EXPECT_EQ(cascade.ComputedValue("--c"), "lab(1 0 2)");
  }
}

// The Typed OM shows a url() as an image where the syntax takes it as one,
// also once the value is computed.
TEST(CustomPropertyTest, UrlsOfImages) {
  constexpr std::string_view kUrl = "url(data:,a)";
  constexpr std::string_view kPair =
      "light-dark(url(data:,a), light-dark(url(data:,b), url(data:,c)))";
  const struct {
    std::string_view syntax;
    std::string_view value;
    std::string_view color_scheme;
    bool is_image;
  } kCases[] = {
      {"<url>", kUrl, "light", false},
      {"<image>", kUrl, "light", true},
      {"<url> | <image>", kUrl, "light", false},
      {"<image> | <url>", kUrl, "light", true},
      {"<image>", kPair, "light", true},
      {"<image>", kPair, "dark", true},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(base::StrCat({test.syntax, " ", test.value}));
    const std::string rules =
        base::StrCat({Rule("--initial", test.syntax, test.value),
                      Rule("--set", test.syntax, kUrl)});
    TestCascade cascade({.properties = rules});
    cascade.Add(base::StrCat(
        {"color-scheme: ", test.color_scheme, "; --set: ", test.value}));
    cascade.Apply();
    const scoped_refptr<const ComputedStyle> style = cascade.Style();
    for (const std::u16string_view name : {u"--initial", u"--set"}) {
      const scoped_refptr<const CssValue> value =
          CustomPropertyValue(*style, name);
      const auto* const url = DynamicTo<CssUriValue>(value.get());
      ASSERT_TRUE(url);
      EXPECT_EQ(url->is_registered_image(), test.is_image);
    }
  }
}

// Chrome 157 resolves the URL of a <url> alone.
TEST(CustomPropertyTest, RelativeUrls) {
  const std::string rules =
      base::StrCat({Rule("--initial-image", "<image>", "url(a)"),
                    Rule("--image", "<image>", "url(data:,a)"),
                    Rule("--images", "<image>+", "url(data:,a)"),
                    Rule("--url", "<url>", "url(data:,a)")});
  TestCascade cascade({.properties = rules});
  cascade.Add("--image: url(a); --images: url(a) url(b); --url: url(a)");
  cascade.Apply();
  EXPECT_EQ(cascade.ComputedValue("--initial-image"), "url(\"a\")");
  EXPECT_EQ(cascade.ComputedValue("--image"), "url(\"a\")");
  EXPECT_EQ(cascade.ComputedValue("--images"), "url(\"a\") url(\"b\")");
  EXPECT_NE(cascade.ComputedValue("--url"), "url(\"a\")");
}

// Chrome 157 drops the function, so that no property takes the value as an
// image.
TEST(CustomPropertyTest, ImageSet) {
  TestCascade cascade({.properties = Rule("--x", "<image>", "url(data:,a)")});
  cascade.Add(
      "--x: image-set('data:,a' 1x, url(data:,b) type('image/png') 2x)");
  cascade.Apply();
  EXPECT_EQ(Text(CustomPropertyValue(*cascade.Style(), u"--x").get()),
            "url(\"data:,a\") 1x, url(\"data:,b\") 2x type(\"image/png\")");
}

// What getComputedStyle() reads: values, not tokens.
TEST(CustomPropertyTest, ComputedValue) {
  TestCascade cascade({.properties = Properties()});
  cascade.Add("--x: 100px; --any: 1em; --z: foo");
  cascade.Apply();
  const scoped_refptr<const ComputedStyle> style = cascade.Style();
  const auto value_of = [&style](std::u16string_view name) {
    return CustomPropertyValue(*style, name);
  };
  EXPECT_TRUE(DynamicTo<CssNumericLiteralValue>(value_of(u"--x")));
  EXPECT_EQ(Text(value_of(u"--x").get()), "100px");
  EXPECT_TRUE(DynamicTo<CssNumericLiteralValue>(value_of(u"--y")));
  EXPECT_EQ(Text(value_of(u"--y").get()), "13px");
  EXPECT_EQ(Text(value_of(u"--color").get()), "rgb(255, 0, 0)");
  EXPECT_TRUE(DynamicTo<CssUnparsedDeclarationValue>(value_of(u"--any")));
  EXPECT_EQ(Text(value_of(u"--any").get()), "1em");
  EXPECT_TRUE(DynamicTo<CssUnparsedDeclarationValue>(value_of(u"--z")));
  EXPECT_EQ(Text(value_of(u"--z").get()), "foo");
  EXPECT_FALSE(value_of(u"--none"));
  EXPECT_FALSE(value_of(u"--unregistered"));
}

TEST(CustomPropertyTest, VariableNames) {
  TestCascade cascade({.properties = Properties()});
  cascade.Add("--x: 100px; --z: foo");
  cascade.Apply();
  std::vector<std::u16string> names = cascade.Style()->GetVariableNames();
  std::ranges::sort(names);
  // --none has no initial value, and nothing set it.
  EXPECT_EQ(names, (std::vector<std::u16string>{
                       u"--any", u"--color", u"--i", u"--integer", u"--number",
                       u"--other", u"--x", u"--y", u"--z"}));
}

TEST(CustomPropertyTest, HasUnsupportedGuaranteedInvalid) {
  const auto is_invalid = [](std::u16string_view name,
                             std::u16string_view text) {
    TestCascade cascade({.properties = Properties()});
    ApplyProperty(CssPropertyRef(name),
                  *base::MakeRefCounted<CssUnparsedDeclarationValue>(
                      CssVariableData::Create(text, false, false, false),
                      /*context=*/nullptr),
                  cascade.state());
    return cascade.state().HasUnsupportedGuaranteedInvalid();
  };
  EXPECT_FALSE(is_invalid(u"--x", u"1px"));
  EXPECT_TRUE(is_invalid(u"--x", u"red"));
  EXPECT_FALSE(is_invalid(u"--any", u"red"));
  EXPECT_FALSE(is_invalid(u"--z", u"red"));
}

TEST(CustomPropertyTest, InitialDataEqual) {
  const auto style_with = [](std::string_view initial) {
    const std::string rule = Rule("--x", "<length>", initial);
    TestCascade cascade({.properties = rule});
    cascade.Apply();
    return cascade.Style();
  };
  EXPECT_TRUE(*style_with("1px") == *style_with("1px"));
  EXPECT_FALSE(*style_with("1px") == *style_with("2px"));
  EXPECT_FALSE(TestInitialStyle().InitialData());
}

}  // namespace mitto
