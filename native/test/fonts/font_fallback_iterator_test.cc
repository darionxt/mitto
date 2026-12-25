// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which fonts text tries one after the other. Blink's test is the first one,
// which compares what the iterators give. The others are of a page's faces that
// are for some characters alone.
//
// Upstream: third_party/blink/renderer/platform/fonts/font_fallback_iterator_test.cc

#include "mitto/fonts/font_fallback_iterator.h"

#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_data_for_range_set.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_fallback_priority.h"
#include "mitto/fonts/harfbuzz_shaper.h"
#include "mitto/fonts/shape_result.h"
#include "mitto/fonts/unicode_range_set.h"
#include "mitto/test/fonts/font_test_helpers.h"
#include "mitto/test/fonts/test_font_selector.h"
#include "mitto/test/unit_test.h"

namespace mitto::fonts {

namespace {

using HintCharList = FontFallbackIterator::HintCharList;
using FaceNames = std::vector<std::string>;

constexpr UnicodeRange kLetters = {.from = 'a', .to = 'z'};
constexpr UnicodeRange kDigits = {.from = '0', .to = '9'};

constexpr std::string_view kStandard = "TimesNewRomanPSMT";

scoped_refptr<TestFontSelector> MakeSelector(
    std::initializer_list<TestFace> faces) {
  auto selector = base::MakeRefCounted<TestFontSelector>(TestFontCache());
  for (const TestFace& face : faces) {
    selector->AddFace(face);
  }
  return selector;
}

std::string NextFace(FontFallbackIterator& iterator, const HintCharList& hint) {
  const FontDataForRangeSet next = iterator.Next(hint);
  return next.font_data ? FaceNameOf(*next.font_data) : "none";
}

// The face of each glyph of `text`.
FaceNames FacesOf(const Font& font, std::u16string_view text) {
  FaceNames faces;
  for (const TestGlyph& glyph : GlyphsOf(font.Shape(text))) {
    faces.push_back(FaceNameOf(*glyph.font));
  }
  return faces;
}

TEST(FontFallbackIteratorTest, ResetWithFallbackPriority) {
  const Font font(TestFontCache(), TestFontDescription(u"Consolas"));
  for (const FontFallbackPriority priority :
       {FontFallbackPriority::kText, FontFallbackPriority::kEmojiText,
        FontFallbackPriority::kEmojiEmoji}) {
    FontFallbackIterator iterator(TestFontCache(), font, priority);
    FontFallbackIterator iterator_reset(TestFontCache(), font, priority);
    // The first font needs no hint.
    iterator_reset.Next(HintCharList());
    iterator_reset.Reset();

    for (int i = 0; i < 4; ++i) {
      EXPECT_EQ(NextFace(iterator_reset, {0x1F600}),
                NextFace(iterator, {0x1F600}));
    }
    EXPECT_EQ(iterator_reset.HasNext(), iterator.HasNext());
  }
}

TEST(FontFallbackIteratorTest, FacesForSomeCharacters) {
  const auto selector = MakeSelector(
      {{.family = u"One", .font = u"Consolas", .ranges = {kLetters}},
       {.family = u"One",
        .font = u"Verdana",
        .ranges = {kDigits},
        .is_loaded = false}});
  FontDescription description = TestFontDescription(u"One");
  description.families.push_back({.name = u"Arial"});
  const Font font(TestFontCache(), description, selector.get());

  // A face that has none of the characters is left out, and does not load.
  FontFallbackIterator letters(TestFontCache(), font,
                               FontFallbackPriority::kText);
  EXPECT_TRUE(letters.NeedsHintList());
  const FontDataForRangeSet first = letters.Next({'a'});
  EXPECT_EQ(FaceNameOf(*first.font_data), "Consolas");
  EXPECT_TRUE(first.Contains('a'));
  EXPECT_FALSE(first.Contains('0'));
  EXPECT_TRUE(letters.NeedsHintList());
  EXPECT_EQ(NextFace(letters, {'a'}), "ArialMT");
  EXPECT_FALSE(letters.NeedsHintList());
  EXPECT_EQ(selector->loads(), TestNames());

  // Any of the characters makes one load, and until it is there the next
  // family comes.
  FontFallbackIterator both(TestFontCache(), font, FontFallbackPriority::kText);
  EXPECT_EQ(NextFace(both, {'a', '0'}), "Consolas");
  EXPECT_EQ(NextFace(both, {'0'}), "ArialMT");
  EXPECT_EQ(selector->loads(), TestNames({u"Verdana"}));

  selector->FinishLoad(u"Verdana");
  FontFallbackIterator loaded(TestFontCache(), font,
                              FontFallbackPriority::kText);
  EXPECT_EQ(NextFace(loaded, {'0'}), "Verdana");
  EXPECT_EQ(NextFace(loaded, {'0'}), "ArialMT");
}

TEST(FontFallbackIteratorTest, OneLoadForACharacter) {
  for (const bool is_data_url : {false, true}) {
    const auto selector = MakeSelector({{.family = u"One",
                                         .font = u"Consolas",
                                         .ranges = {kDigits},
                                         .is_loaded = false},
                                        {.family = u"One",
                                         .font = u"Verdana",
                                         .is_loaded = false,
                                         .is_data_url = is_data_url}});
    const Font font(TestFontCache(), TestFontDescription(u"One"),
                    selector.get());
    FontFallbackIterator iterator(TestFontCache(), font,
                                  FontFallbackPriority::kText);
    EXPECT_EQ(NextFace(iterator, {'0'}), kStandard);
    // The second face has the digit too, but waits for the first, unless its
    // load takes nothing from the network.
    EXPECT_EQ(selector->loads(), is_data_url
                                     ? TestNames({u"Consolas", u"Verdana"})
                                     : TestNames({u"Consolas"}));

    // A character that the first does not have makes it load as well.
    iterator.Reset();
    EXPECT_EQ(NextFace(iterator, {'0', 'a'}), kStandard);
    EXPECT_EQ(selector->loads(), TestNames({u"Consolas", u"Verdana"}));
  }
}

TEST(FontFallbackIteratorTest, AFontForSomeCharactersComesAgain) {
  FontDescription description = TestFontDescription(u"One");
  description.families.push_back({.name = u"Arial"});

  const auto some = MakeSelector(
      {{.family = u"One", .font = u"Arial", .ranges = {kLetters}}});
  const Font some_font(TestFontCache(), description, some.get());
  FontFallbackIterator again(TestFontCache(), some_font,
                             FontFallbackPriority::kText);
  EXPECT_EQ(NextFace(again, {'a'}), "ArialMT");
  EXPECT_EQ(NextFace(again, {'a'}), "ArialMT");
  EXPECT_EQ(NextFace(again, {'a'}), kStandard);

  const auto all = MakeSelector({{.family = u"One", .font = u"Arial"}});
  const Font all_font(TestFontCache(), description, all.get());
  FontFallbackIterator once(TestFontCache(), all_font,
                            FontFallbackPriority::kText);
  EXPECT_EQ(NextFace(once, {'a'}), "ArialMT");
  EXPECT_EQ(NextFace(once, {'a'}), kStandard);
}

TEST(HarfBuzzShaperTest, FacesForSomeCharacters) {
  const auto selector = MakeSelector(
      {{.family = u"One", .font = u"Consolas", .ranges = {kLetters}},
       {.family = u"One",
        .font = u"Verdana",
        .ranges = {kDigits},
        .is_loaded = false}});
  const Font font(TestFontCache(), TestFontDescription(u"One"), selector.get());

  EXPECT_EQ(FacesOf(font, u"ab"), FaceNames({"Consolas", "Consolas"}));
  EXPECT_EQ(selector->loads(), TestNames());

  // Consolas has "-" and the digits, but the page has it for the letters alone.
  const std::string standard(kStandard);
  EXPECT_EQ(FacesOf(font, u"a-01b"),
            FaceNames({"Consolas", standard, standard, standard, "Consolas"}));
  EXPECT_EQ(selector->loads(), TestNames({u"Verdana"}));

  selector->FinishLoad(u"Verdana");
  EXPECT_EQ(FacesOf(font, u"a-01b"), FaceNames({"Consolas", standard, "Verdana",
                                                "Verdana", "Consolas"}));
}

TEST(HarfBuzzShaperTest, TextAroundAPartBeginsLoads) {
  const auto selector = MakeSelector(
      {{.family = u"One", .font = u"Consolas", .ranges = {kLetters}},
       {.family = u"One",
        .font = u"Verdana",
        .ranges = {kDigits},
        .is_loaded = false}});
  const Font font(TestFontCache(), TestFontDescription(u"One"), selector.get());

  // As in Blink, a part asks its first font with the whole run of text.
  const HarfBuzzShaper shaper(TestFontCache(), u"ab01");
  const ShapeResult part = shaper.Shape(font, TextDirection::kLtr, 0, 2);
  EXPECT_EQ(part.EndIndex(), 2u);
  const std::vector<TestGlyph> glyphs = GlyphsOf(part);
  ASSERT_EQ(glyphs.size(), 2u);
  EXPECT_EQ(FaceNameOf(*glyphs.front().font), "Consolas");
  EXPECT_EQ(FaceNameOf(*glyphs.back().font), "Consolas");
  EXPECT_EQ(selector->loads(), TestNames());

  // The digits' face comes second in the family. As the first, it loads.
  const auto digits_first = MakeSelector(
      {{.family = u"One",
        .font = u"Verdana",
        .ranges = {kDigits},
        .is_loaded = false},
       {.family = u"One", .font = u"Consolas", .ranges = {kLetters}}});
  const Font digits_font(TestFontCache(), TestFontDescription(u"One"),
                         digits_first.get());
  shaper.Shape(digits_font, TextDirection::kLtr, 0, 2);
  EXPECT_EQ(digits_first->loads(), TestNames({u"Verdana"}));
}

}  // namespace

}  // namespace mitto::fonts
