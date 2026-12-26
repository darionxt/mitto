// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of Blink's tests of the font that a script names, with those of a
// document that has a root element.
//
// Upstream: third_party/blink/renderer/core/css/resolver/font_style_resolver_test.cc

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_property_value.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/style_resolver.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

// What `font` asks for in the document, or nullopt for one that is not valid.
std::optional<fonts::FontDescription> FontOf(const StyledDocument& document,
                                             std::u16string_view font) {
  const std::vector<CssPropertyValue> properties = CssPropertyParser::ParseFont(
      font, *document->MakeCssParserContext(CssParserMode::kHtmlStandardMode));
  if (properties.empty()) {
    return std::nullopt;
  }
  return ComputeFont(properties, document.Engine());
}

// `font` in a document without a root element.
std::optional<fonts::FontDescription> FontWithoutRoot(
    std::u16string_view font) {
  const StyledDocument document(u"");
  document->RemoveChildren();
  return FontOf(document, font);
}

TEST(ComputeFontTest, Simple) {
  const std::optional<fonts::FontDescription> font =
      FontWithoutRoot(u"15px Ahem");
  ASSERT_TRUE(font);
  EXPECT_EQ(font->specified_size, 15);
  EXPECT_EQ(font->computed_size, 15);
  ASSERT_EQ(font->families.size(), 1u);
  EXPECT_EQ(font->families[0].name, u"Ahem");
}

TEST(ComputeFontTest, Invalid) {
  for (const std::u16string_view font :
       {u"-1px Ahem", u"wrong 1px Ahem", u"wrong wrong wrong 1px Ahem"}) {
    EXPECT_FALSE(FontWithoutRoot(font));
    EXPECT_FALSE(FontOf(StyledDocument(u"<p>x</p>"), font));
  }
}

// Nothing is there for the value to go by.
TEST(ComputeFontTest, ElementDependentCalc) {
  for (const std::u16string_view font :
       {u"calc(sibling-index()) 1px Ahem",
        u"oblique calc(sibling-index() * 1deg) 1px Ahem",
        u"calc(sibling-index() * 1px) Ahem"}) {
    EXPECT_FALSE(FontWithoutRoot(font));
    EXPECT_TRUE(FontOf(StyledDocument(u"<p>x</p>"), font));
  }
}

// The Baselines' Pages find Helvetica by 16px once text of 16 pixels of the
// display's had it, at each scale of the display.
TEST(ComputeFontTest, TheScaleOfTheDisplayChangesNoSize) {
  const StyledDocument document(u"<p>x</p>", {.scale = 1.5});
  document.RootStyle();
  const std::optional<fonts::FontDescription> font =
      FontOf(document, u"16px Ahem");
  ASSERT_TRUE(font);
  EXPECT_EQ(font->computed_size, 16);

  document->RemoveChildren();
  const std::optional<fonts::FontDescription> without_root =
      FontOf(document, u"16px Ahem");
  ASSERT_TRUE(without_root);
  EXPECT_EQ(without_root->computed_size, 16);
}

// load-goes-by-the-root in tests/test_page_font_face_set.py: by the root's
// style as it last was.
TEST(ComputeFontTest, GoesByTheRoot) {
  const StyledDocument document(
      u"<style>html { font: 300 10px serif }</style><p>x</p>");
  const auto weight = [&document] {
    const std::optional<fonts::FontDescription> font =
        FontOf(document, u"bolder 2em Ahem");
    CHECK(font);
    return font->GetFontSelectionRequest().weight;
  };
  EXPECT_EQ(weight(), fonts::FontSelectionValue(700));

  document.RootStyle();
  EXPECT_EQ(weight(), fonts::FontSelectionValue(400));

  document->DocumentElement()->SetAttributeWithoutValidation(
      u"style", u"font-weight: 500");
  EXPECT_EQ(weight(), fonts::FontSelectionValue(400));

  document.RootStyle();
  EXPECT_EQ(weight(), fonts::FontSelectionValue(700));
}

}  // namespace

}  // namespace mitto
