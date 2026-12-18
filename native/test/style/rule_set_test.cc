// Copyright (c) 2014, Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
// 3. Neither the name of Opera Software ASA nor the names of its
//    contributors may be used to endorse or promote products derived
//    from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
// FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
// COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
// INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
// HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
// OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Blink's own tests of where a rule is kept, with others for conditions,
// imports and layers. Those of @scope and of the matchers of attribute values
// are left out.
//
// Upstream: third_party/blink/renderer/core/css/rule_set_test.cc

#include "mitto/style/rule_set.h"

#include <memory>
#include <string>
#include <string_view>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/css/media_values.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

std::unique_ptr<StyleSheetRules> Parse(std::u16string_view text) {
  return ParseStyleSheet(text, MakeTestParserContext());
}

MediaValues ScreenOfWidth(double width) {
  MediaValues values;
  values.media_type = "screen";
  values.viewport_width = width;
  return values;
}

scoped_refptr<const RuleSet> MakeRuleSet(std::u16string_view text) {
  const MediaValues values = ScreenOfWidth(800);
  const std::unique_ptr<StyleSheetRules> sheet = Parse(text);
  return base::MakeRefCounted<RuleSet>(StyleSheetWithImports(sheet.get()),
                                       MediaQueryEvaluator(values));
}

// The full name of the layer of the only rule for `id`, or "" for none. The
// name of an anonymous layer is "".
std::string LayerOf(const RuleSet& rule_set, std::u16string_view id) {
  const base::span<const RuleData> rules = rule_set.IdRules(id);
  if (rules.size() != 1) {
    return "not one rule";
  }
  const CascadeLayer* const layer = rules.front().Layer();
  return layer ? base::UTF16ToUTF8(layer->Name()) : "none";
}

}  // namespace

// A rule keeps 24 bits of its selector's specificity, as Blink's RuleData does,
// so the bit that a full argument of :nth-child() carries out is dropped.
TEST(RuleSetTest, SpecificityHasTwentyFourBits) {
  std::u16string argument;
  for (int i = 0; i < 255; ++i) {
    argument += i ? u" c" : u"c";
  }
  for (int i = 0; i < 255; ++i) {
    argument += u"#a.b";
  }
  const auto rule_set =
      MakeRuleSet(base::StrCat({u":nth-child(1 of ", argument, u") { }"}));
  ASSERT_EQ(rule_set->UniversalRules().size(), 1u);
  EXPECT_EQ(rule_set->UniversalRules()[0].Selector().Specificity(), 0x10000ffu);
  EXPECT_EQ(rule_set->UniversalRules()[0].Specificity(), 0x0000ffu);
}

TEST(RuleSetTest, CustomPseudoElements) {
  const auto rule_set = MakeRuleSet(u"summary::-webkit-details-marker { }");
  EXPECT_EQ(
      rule_set->UaShadowPseudoElementRules(u"-webkit-details-marker").size(),
      1u);
  EXPECT_TRUE(rule_set->TagRules(u"summary").empty());
}

// What is the rarest of an element is taken, wherever it stands.
TEST(RuleSetTest, IdClassAttributeTag) {
  EXPECT_EQ(MakeRuleSet(u"#id { }")->IdRules(u"id").size(), 1u);
  EXPECT_EQ(MakeRuleSet(u".class#id { }")->IdRules(u"id").size(), 1u);
  EXPECT_EQ(MakeRuleSet(u"#id.class { }")->IdRules(u"id").size(), 1u);
  EXPECT_EQ(MakeRuleSet(u"[attr]#id { }")->IdRules(u"id").size(), 1u);
  EXPECT_EQ(MakeRuleSet(u"div[attr]#id { }")->IdRules(u"id").size(), 1u);
  EXPECT_EQ(MakeRuleSet(u"div:nth-child(2) { }")->TagRules(u"div").size(), 1u);

  const auto tag_and_attribute = MakeRuleSet(u"div[attr] { }");
  EXPECT_EQ(tag_and_attribute->AttributeRules(u"attr").size(), 1u);
  EXPECT_TRUE(tag_and_attribute->TagRules(u"div").empty());

  const auto classes = MakeRuleSet(u".a.b.c { }");
  EXPECT_TRUE(classes->ClassRules(u"a").empty());
  EXPECT_TRUE(classes->ClassRules(u"b").empty());
  EXPECT_EQ(classes->ClassRules(u"c").size(), 1u);

  const auto attribute_and_class = MakeRuleSet(u"[attr].class { }");
  EXPECT_TRUE(attribute_and_class->AttributeRules(u"attr").empty());
  EXPECT_EQ(attribute_and_class->ClassRules(u"class").size(), 1u);
}

TEST(RuleSetTest, InputType) {
  const auto rule_set = MakeRuleSet(
      u"input[type=RADIO i] { } input[type=radio] { } input[type^=r] { } "
      u"input[name=radio] { } [type=radio] { }");
  EXPECT_EQ(rule_set->InputRules(u"radio").size(), 2u);
  EXPECT_EQ(rule_set->AttributeRules(u"type").size(), 2u);
  EXPECT_EQ(rule_set->AttributeRules(u"name").size(), 1u);
  EXPECT_TRUE(rule_set->TagRules(u"input").empty());
}

TEST(RuleSetTest, Host) {
  EXPECT_EQ(MakeRuleSet(u":host { } :not(:not(:host)):host { }")
                ->ShadowHostRules()
                .size(),
            2u);
  EXPECT_EQ(MakeRuleSet(u":host(#x) { }")->ShadowHostRules().size(), 1u);
  EXPECT_EQ(MakeRuleSet(u":host-context(*) { }")->ShadowHostRules().size(), 1u);
  EXPECT_EQ(MakeRuleSet(u":host-context(#x) { }")->ShadowHostRules().size(),
            1u);
  EXPECT_TRUE(MakeRuleSet(u".foo:host { }")->ShadowHostRules().empty());
  EXPECT_TRUE(
      MakeRuleSet(u".foo:host-context(*) { }")->ShadowHostRules().empty());

  const auto ancestors =
      MakeRuleSet(u":host-context(#x) .y, :host(.a) > #b { }");
  EXPECT_TRUE(ancestors->ShadowHostRules().empty());
  EXPECT_EQ(ancestors->IdRules(u"b").size(), 1u);
  EXPECT_EQ(ancestors->ClassRules(u"y").size(), 1u);
}

// The host matches only what says so of it.
TEST(RuleSetTest, UniversalRulesForHost) {
  const auto without = MakeRuleSet(u"* { } :not(.a) { }");
  EXPECT_EQ(without->UniversalRules().size(), 2u);
  EXPECT_FALSE(without->MustCheckUniversalRulesForShadowHost());

  const auto with = MakeRuleSet(u":is(:host, .a) { }");
  EXPECT_EQ(with->UniversalRules().size(), 1u);
  EXPECT_TRUE(with->MustCheckUniversalRulesForShadowHost());
  EXPECT_TRUE(
      MakeRuleSet(u":scope { }")->MustCheckUniversalRulesForShadowHost());
}

TEST(RuleSetTest, Focus) {
  const auto rule_set = MakeRuleSet(u":focus { } [attr]:focus { }");
  EXPECT_EQ(rule_set->FocusPseudoClassRules().size(), 2u);
  EXPECT_TRUE(rule_set->AttributeRules(u"attr").empty());
  EXPECT_EQ(MakeRuleSet(u"a:focus-visible { }")
                ->FocusVisiblePseudoClassRules()
                .size(),
            1u);
}

// Blink adds a rule with :link or :visited twice, once for visited links.
TEST(RuleSetTest, LinkVisited) {
  const auto rule_set = MakeRuleSet(
      u":link { } [attr]:link { } :visited { } [attr]:visited { } "
      u":-webkit-any-link { } [attr]:-webkit-any-link { }");
  EXPECT_EQ(rule_set->LinkPseudoClassRules().size(), 3u);
  EXPECT_EQ(rule_set->AttributeRules(u"attr").size(), 3u);
}

TEST(RuleSetTest, PseudoElements) {
  EXPECT_EQ(
      MakeRuleSet(u"::cue(b) { } video::cue(u) { }")->CuePseudoRules().size(),
      2u);
  EXPECT_EQ(MakeRuleSet(u"::placeholder { } input::placeholder { }")
                ->UaShadowPseudoElementRules(u"-webkit-input-placeholder")
                .size(),
            2u);
  EXPECT_EQ(
      MakeRuleSet(u".a::-webkit-scrollbar-thumb { }")->ScrollbarRules().size(),
      1u);
  // Drawn by the element, which must have what stands before.
  const auto before = MakeRuleSet(u".a::before { } ::after { }");
  EXPECT_EQ(before->ClassRules(u"a").size(), 1u);
  EXPECT_EQ(before->UniversalRules().size(), 1u);
}

TEST(RuleSetTest, Part) {
  EXPECT_EQ(MakeRuleSet(u"::part(dummy):disabled, #id::part(dummy) { }")
                ->PartPseudoRules()
                .size(),
            2u);
  EXPECT_EQ(MakeRuleSet(u"::part(p)::before { }")->PartPseudoRules().size(),
            1u);
  EXPECT_EQ(MakeRuleSet(u"::part(p):focus { }")->PartPseudoRules().size(), 1u);
  EXPECT_EQ(MakeRuleSet(u"::part(p):link { }")->PartPseudoRules().size(), 1u);

  const auto button = MakeRuleSet(u"::part(p)::file-selector-button { }");
  EXPECT_EQ(
      button->UaShadowPseudoElementRules(u"-webkit-file-upload-button").size(),
      1u);
  EXPECT_TRUE(button->PartPseudoRules().empty());
}

TEST(RuleSetTest, Slotted) {
  for (const char16_t* const text :
       {u"::slotted(.a) { }", u"::slotted(.a)::before { }",
        u"::slotted(.a)::file-selector-button { }"}) {
    SCOPED_TRACE(text);
    EXPECT_EQ(MakeRuleSet(text)->SlottedPseudoElementRules().size(), 1u);
  }
}

TEST(RuleSetTest, SelectorLists) {
  for (const char16_t* const text :
       {u":is(.a) { }", u":where(.a) { }", u":where(:is(.a)) { }"}) {
    SCOPED_TRACE(text);
    EXPECT_EQ(MakeRuleSet(text)->ClassRules(u"a").size(), 1u);
  }
  EXPECT_EQ(MakeRuleSet(u":is(.a, .b) { }")->UniversalRules().size(), 1u);
  EXPECT_EQ(MakeRuleSet(u":where(.a, .b) { }")->UniversalRules().size(), 1u);
}

TEST(RuleSetTest, ParentPseudo) {
  const auto single = MakeRuleSet(u".a { & { color: green; } }");
  EXPECT_TRUE(single->UniversalRules().empty());
  EXPECT_EQ(single->ClassRules(u"a").size(), 2u);

  const auto multiple = MakeRuleSet(u".a, .b { & { color: green; } }");
  EXPECT_EQ(multiple->UniversalRules().size(), 1u);
  EXPECT_EQ(multiple->ClassRules(u"a").size(), 1u);
  EXPECT_EQ(multiple->ClassRules(u"b").size(), 1u);
}

TEST(RuleSetTest, SelectorIndexLimit) {
  std::u16string text;
  for (int i = 0; i < 8191; ++i) {
    text += u"div,";
  }
  text += u"b,span {}";
  const auto rule_set = MakeRuleSet(text);
  EXPECT_EQ(rule_set->TagRules(u"b").size(), 1u);
  EXPECT_TRUE(rule_set->TagRules(u"span").empty());
}

TEST(RuleSetTest, RuleDataPositionLimit) {
  // 64 rules of as many selectors each, and one more.
  std::u16string selectors(u"a");
  for (int i = 1; i < 4096; ++i) {
    selectors += u",a";
  }
  std::u16string text;
  for (int i = 0; i < 64; ++i) {
    text += selectors + u"{}";
  }
  EXPECT_EQ(MakeRuleSet(text)->RuleCount(), RuleData::kMaxRules);
  EXPECT_EQ(MakeRuleSet(text + u"b{}")->RuleCount(), RuleData::kMaxRules);
}

// The order in the sheet, with the rules in others in their place.
TEST(RuleSetTest, Positions) {
  const auto rule_set = MakeRuleSet(
      u"#a, #b { color: red; #c { } color: green; } "
      u"@media screen { #d { @starting-style { color: red; } } } #e { }");
  const auto position = [&](std::u16string_view id, size_t index = 0) {
    return rule_set->IdRules(id)[index].Position();
  };
  ASSERT_EQ(rule_set->IdRules(u"a").size(), 2u);
  EXPECT_EQ(position(u"a"), 0u);
  EXPECT_EQ(position(u"b"), 1u);
  EXPECT_EQ(position(u"c"), 2u);
  // The declarations after the nested rule, with the selectors of the outer.
  EXPECT_EQ(position(u"a", 1), 3u);
  EXPECT_EQ(position(u"b", 1), 4u);
  ASSERT_EQ(rule_set->IdRules(u"d").size(), 2u);
  EXPECT_EQ(position(u"d"), 5u);
  EXPECT_EQ(position(u"d", 1), 6u);
  EXPECT_FALSE(rule_set->IdRules(u"d")[0].IsStartingStyle());
  EXPECT_TRUE(rule_set->IdRules(u"d")[1].IsStartingStyle());
  EXPECT_EQ(position(u"e"), 7u);
  EXPECT_EQ(rule_set->RuleCount(), 8u);
}

TEST(RuleSetTest, PropertyFilter) {
  const auto filter = [](std::u16string_view selector) {
    const auto rule_set = MakeRuleSet(std::u16string(selector) + u"{}");
    // Where ::cue, ::cue() and the others are kept.
    for (const base::span<const RuleData> rules :
         {rule_set->UaShadowPseudoElementRules(u"cue"),
          rule_set->CuePseudoRules(), rule_set->TagRules(u"a")}) {
      if (!rules.empty()) {
        return rules.front().PropertyFilter();
      }
    }
    NOTREACHED();
  };
  EXPECT_EQ(filter(u"a"), ValidPropertyFilter::kNoFilter);
  EXPECT_EQ(filter(u"a::before"), ValidPropertyFilter::kNoFilter);
  EXPECT_EQ(filter(u"a::cue"), ValidPropertyFilter::kCue);
  EXPECT_EQ(filter(u"a::cue(b)"), ValidPropertyFilter::kCue);
  EXPECT_EQ(filter(u"a::first-letter"), ValidPropertyFilter::kFirstLetter);
  EXPECT_EQ(filter(u"a::first-line"), ValidPropertyFilter::kFirstLine);
  EXPECT_EQ(filter(u"a::marker"), ValidPropertyFilter::kMarker);
  EXPECT_EQ(filter(u"a::before::marker"), ValidPropertyFilter::kMarker);
  EXPECT_EQ(filter(u"a::selection"), ValidPropertyFilter::kHighlight);
  EXPECT_EQ(filter(u"a::highlight(x)"), ValidPropertyFilter::kHighlight);
}

TEST(RuleSetTest, Conditions) {
  const std::unique_ptr<StyleSheetRules> sheet = Parse(
      u"@media (min-width: 600px) { #wide { } } @media print { #print { } } "
      u"@supports (color: red) { #supported { } } "
      u"@supports (color: nothing) { #unsupported { } }");
  const auto make = [&sheet](double width) {
    const MediaValues values = ScreenOfWidth(width);
    return base::MakeRefCounted<RuleSet>(StyleSheetWithImports(sheet.get()),
                                         MediaQueryEvaluator(values));
  };
  const auto did_change = [](const RuleSet& rule_set, double width) {
    const MediaValues values = ScreenOfWidth(width);
    return rule_set.DidMediaQueryResultsChange(MediaQueryEvaluator(values));
  };

  const auto wide = make(800);
  EXPECT_EQ(wide->IdRules(u"wide").size(), 1u);
  EXPECT_TRUE(wide->IdRules(u"print").empty());
  EXPECT_EQ(wide->IdRules(u"supported").size(), 1u);
  EXPECT_TRUE(wide->IdRules(u"unsupported").empty());
  EXPECT_FALSE(did_change(*wide, 600));
  EXPECT_TRUE(did_change(*wide, 599));

  const auto narrow = make(599);
  EXPECT_TRUE(narrow->IdRules(u"wide").empty());
  EXPECT_FALSE(did_change(*narrow, 100));
  EXPECT_TRUE(did_change(*narrow, 600));
}

TEST(RuleSetTest, OtherRules) {
  const auto rule_set = MakeRuleSet(
      u"@page { margin: 0; } @font-face { font-family: a; src: local(a); } "
      u"@layer b { @keyframes c { } @property --d { syntax: '*'; inherits: "
      u"true; } } @keyframes e { }");
  ASSERT_EQ(rule_set->PageRules().size(), 1u);
  EXPECT_FALSE(rule_set->PageRules().front().layer);
  EXPECT_EQ(rule_set->FontFaceRules().size(), 1u);
  ASSERT_EQ(rule_set->KeyframesRules().size(), 2u);
  EXPECT_TRUE(rule_set->KeyframesRules()[0].layer);
  EXPECT_FALSE(rule_set->KeyframesRules()[1].layer);
  ASSERT_EQ(rule_set->PropertyRules().size(), 1u);
  EXPECT_EQ(rule_set->PropertyRules().front().layer,
            rule_set->KeyframesRules()[0].layer);
}

TEST(RuleSetCascadeLayerTest, NoLayer) {
  const auto rule_set = MakeRuleSet(u"#no-layers { }");
  EXPECT_FALSE(rule_set->CascadeLayers());
  EXPECT_FALSE(rule_set->IdRules(u"no-layers").front().Layer());
}

TEST(RuleSetCascadeLayerTest, Basic) {
  const auto rule_set = MakeRuleSet(
      u"#zero { } @layer foo { #one { } #two { } @layer bar { #three { } "
      u"#four { } } #five { } } #six { }");
  ASSERT_TRUE(rule_set->CascadeLayers());
  EXPECT_EQ(rule_set->CascadeLayers()->ToStringForTesting(), "foo,foo.bar");
  EXPECT_EQ(LayerOf(*rule_set, u"zero"), "none");
  EXPECT_EQ(LayerOf(*rule_set, u"one"), "foo");
  EXPECT_EQ(LayerOf(*rule_set, u"two"), "foo");
  EXPECT_EQ(LayerOf(*rule_set, u"three"), "bar");
  EXPECT_EQ(LayerOf(*rule_set, u"four"), "bar");
  EXPECT_EQ(LayerOf(*rule_set, u"five"), "foo");
  EXPECT_EQ(LayerOf(*rule_set, u"six"), "none");
}

TEST(RuleSetCascadeLayerTest, NestingAndFlatListName) {
  const auto rule_set = MakeRuleSet(
      u"@layer foo { @layer bar { #zero { } #one { } } } "
      u"@layer foo.bar { #two { } #three { } }");
  EXPECT_EQ(rule_set->CascadeLayers()->ToStringForTesting(), "foo,foo.bar");
  const CascadeLayer* const bar = rule_set->IdRules(u"zero").front().Layer();
  for (const char16_t* const id : {u"one", u"two", u"three"}) {
    SCOPED_TRACE(id);
    EXPECT_EQ(rule_set->IdRules(id).front().Layer(), bar);
  }
}

TEST(RuleSetCascadeLayerTest, LayerStatementOrdering) {
  const auto rule_set = MakeRuleSet(
      u"@layer foo, bar, foo.baz; @layer bar { #zero { } } "
      u"@layer foo { #one { } @layer baz { #two { } } }");
  EXPECT_EQ(rule_set->CascadeLayers()->ToStringForTesting(), "foo,foo.baz,bar");
  EXPECT_EQ(LayerOf(*rule_set, u"zero"), "bar");
  EXPECT_EQ(LayerOf(*rule_set, u"one"), "foo");
  EXPECT_EQ(LayerOf(*rule_set, u"two"), "baz");
}

TEST(RuleSetCascadeLayerTest, LayerStatementsBeforeAndAfterImport) {
  const std::unique_ptr<StyleSheetRules> sheet = Parse(
      u"@layer foo, bar; @import url(/sheet.css) layer(bar); "
      u"@layer baz, bar, foo; @layer foo { #two { } #three { } } "
      u"@layer baz { #four { } }");
  const std::unique_ptr<StyleSheetRules> imported =
      Parse(u"#zero { } @layer qux { #one { } }");
  StyleSheetWithImports with_imports(sheet.get());
  with_imports.imports.emplace_back(imported.get());
  const MediaValues values = ScreenOfWidth(800);
  const auto rule_set =
      base::MakeRefCounted<RuleSet>(with_imports, MediaQueryEvaluator(values));

  EXPECT_EQ(rule_set->CascadeLayers()->ToStringForTesting(),
            "foo,bar,bar.qux,baz");
  EXPECT_EQ(LayerOf(*rule_set, u"zero"), "bar");
  EXPECT_EQ(LayerOf(*rule_set, u"one"), "qux");
  EXPECT_EQ(LayerOf(*rule_set, u"two"), "foo");
  EXPECT_EQ(LayerOf(*rule_set, u"three"), "foo");
  EXPECT_EQ(LayerOf(*rule_set, u"four"), "baz");
  EXPECT_EQ(rule_set->IdRules(u"zero").front().Position(), 0u);
  EXPECT_EQ(rule_set->IdRules(u"two").front().Position(), 2u);
}

// An import whose sheet has not come still makes its layer, and one that does
// not apply makes none.
TEST(RuleSetCascadeLayerTest, ImportsWithoutSheet) {
  const std::unique_ptr<StyleSheetRules> sheet = Parse(
      u"@import 'a' layer(a); @import 'b' layer(b) print; "
      u"@import 'c' layer(c) supports(not (color: red)); @import 'd' layer;"
      u"@import 'e'; @layer f;");
  const std::unique_ptr<StyleSheetRules> imported = Parse(u"#id { }");
  StyleSheetWithImports with_imports(sheet.get());
  with_imports.imports.emplace_back();
  with_imports.imports.emplace_back(imported.get());
  with_imports.imports.emplace_back(imported.get());
  const MediaValues values = ScreenOfWidth(800);
  const auto rule_set =
      base::MakeRefCounted<RuleSet>(with_imports, MediaQueryEvaluator(values));

  EXPECT_EQ(rule_set->CascadeLayers()->ToStringForTesting(), "a,(anonymous),f");
  EXPECT_EQ(rule_set->RuleCount(), 0u);
}

}  // namespace mitto
