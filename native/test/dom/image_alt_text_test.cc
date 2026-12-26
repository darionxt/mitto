// Copyright 2026 The mitto Authors
// SPDX-License-Identifier: LicenseRef-mitto

// The boxes of an image that has nothing to show but its alternative text: when
// it gets them, their sizes, and the place of the icon in them. No image loads
// here, so an img with an alternative text shows it from the start.
// tests/test_page_image_alt_text.py compares the sizes that a script sees with
// Chrome's.

#include <string>
#include <string_view>

#include "base/strings/strcat.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/layout_object.h"
#include "mitto/test/dom/boxed_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr char16_t kIcon[] = u"alttext-image";
constexpr char16_t kContainer[] = u"alttext-container";

// Each character is 563/64 pixels wide and each line 20 pixels high.
constexpr char16_t kStyle[] =
    u"<style>body { margin: 0 } img, input { font: 16px/20px Consolas; "
    u"margin: 0 }</style><body>";

class ImageDocument final : public BoxedDocument {
 public:
  explicit ImageDocument(std::u16string_view markup,
                         std::u16string_view doctype = u"<!DOCTYPE html>")
      : BoxedDocument(base::StrCat({doctype, kStyle, markup})) {}

  std::string Size(std::u16string_view id) const {
    const std::string place = Place(id);
    return place.substr(0, place.find('@'));
  }

  // What a load that failed does.
  void Fail(std::u16string_view id) const {
    static_cast<HTMLImageElement&>(ById(id)).EnsureFallbackContent();
  }
};

bool HasImageBox(const BoxedDocument& document, std::u16string_view id) {
  document.Update();
  return DynamicTo<LayoutImage>(document.ById(id).GetLayoutObject());
}

TEST(ImageAltTextTest, InALine) {
  const ImageDocument document(
      u"<div><img id=a alt=abc src=x></div>"
      u"<div><img id=b title=abc></div>"
      u"<div><img id=c alt=abc width=100 height=50></div>"
      u"<div><img id=d title=abc width=100></div>"
      u"<div><img id=e alt=abc width=100 height=50 style='display: "
      u"inline-block'></div>"
      u"<div dir=rtl><img id=f alt=abc></div>");
  // The icon and three characters.
  EXPECT_EQ(document.Size(u"a"), "42.390625x20");
  EXPECT_EQ(document.Place(u"a", kIcon), "16x16@0,0");
  EXPECT_EQ(document.Size(u"b"), "42.390625x20");
  // One with a text for its place goes without the size for an image, but for
  // one that is a block.
  EXPECT_EQ(document.Size(u"c"), "42.390625x20");
  EXPECT_EQ(document.Size(u"d"), "42.390625x20");
  EXPECT_EQ(document.Size(u"e"), "100x50");
  EXPECT_EQ(document.Place(u"f", kIcon), "16x16@26.390625,0");
}

// Without an alt attribute, a size for the image is that of what it shows.
TEST(ImageAltTextTest, OfAGivenSize) {
  const ImageDocument document(
      u"<div><img id=a title=abc width=100 height=50></div>"
      u"<div><img id=b title=abc width=10 height=10></div>"
      u"<div><img id=c title=abc width=100 height=17></div>"
      u"<div><img id=d title=abc style='width: 50px; aspect-ratio: 2'></div>"
      u"<div><img id=e title=abc width=100 height=50 style='zoom: 2'></div>");
  EXPECT_EQ(document.Size(u"a"), "100x50");
  // A border and a padding of a pixel are around the icon.
  EXPECT_EQ(document.Place(u"a", kContainer), "100x50@0,0");
  EXPECT_EQ(document.Place(u"a", kIcon), "16x16@2,2");
  // There is no room for the icon.
  EXPECT_EQ(document.Size(u"b"), "10x10");
  EXPECT_EQ(document.Place(u"b", kContainer), "10x10@0,0");
  EXPECT_FALSE(document.ById(u"b", kIcon).GetLayoutObject());
  EXPECT_EQ(document.Place(u"c", kContainer), "100x17@0,0");
  EXPECT_FALSE(document.ById(u"c", kIcon).GetLayoutObject());
  EXPECT_EQ(document.Size(u"d"), "50x25");
  EXPECT_EQ(document.Place(u"d", kContainer), "50x24@0,0");
  EXPECT_EQ(document.Size(u"e"), "200x100");
  EXPECT_EQ(document.Place(u"e", kIcon), "32x32@4,4");
}

TEST(ImageAltTextTest, InQuirksMode) {
  const ImageDocument document(
      u"<div><img id=a alt=abc width=60></div>"
      u"<div><img id=b alt=abc height=30></div>"
      u"<div><img id=c alt=abc width=100 height=50></div>"
      u"<div><img id=d alt=abc></div>",
      /*doctype=*/u"");
  EXPECT_EQ(document.Size(u"a"), "60x60");
  EXPECT_EQ(document.Place(u"a", kIcon), "16x16@2,2");
  EXPECT_EQ(document.Size(u"b"), "30x30");
  EXPECT_EQ(document.Size(u"c"), "100x50");
  EXPECT_EQ(document.Size(u"d"), "42.390625x20");
}

// Without a text, it keeps the box of an image until a load fails, and then
// shows the icon alone, unless its alternative text says that there is nothing.
TEST(ImageAltTextTest, WithoutAText) {
  const ImageDocument document(
      u"<div><img id=a src=x></div><div><img id=b src=x alt=''></div>"
      u"<div><img id=c></div>"
      u"<div><img id=d src=x width=100 height=50 alt=''></div>");
  for (const std::u16string_view id : {u"a", u"b", u"c", u"d"}) {
    EXPECT_TRUE(HasImageBox(document, id));
    document.Fail(id);
    EXPECT_FALSE(HasImageBox(document, id));
  }
  EXPECT_EQ(document.Size(u"a"), "16x16");
  EXPECT_EQ(document.Size(u"b"), "0x0");
  EXPECT_FALSE(document.ById(u"b", kIcon).GetLayoutObject());
  EXPECT_EQ(document.Size(u"c"), "0x0");
  EXPECT_EQ(document.Size(u"d"), "100x50");
  EXPECT_EQ(document.Place(u"d", kIcon), "16x16@2,2");
}

TEST(ImageAltTextTest, Changes) {
  const ImageDocument document(
      u"<div><img id=a alt=abc title=ab></div><div><img id=b></div>");
  document.Update();
  Element& image = document.ById(u"a");
  image.SetAttributeWithoutValidation(u"alt", u"abcdef");
  EXPECT_EQ(document.Size(u"a"), "68.78125x20");
  image.SetAttributeWithoutValidation(u"title", u"a");
  EXPECT_EQ(document.Size(u"a"), "68.78125x20");
  // Its size counts once it is no longer in a line.
  image.SetAttributeWithoutValidation(u"width", u"100");
  EXPECT_EQ(document.Size(u"a"), "68.78125x20");
  document.SetStyle(u"a", u"display: block");
  EXPECT_EQ(document.Size(u"a"), "100x20");
  document.SetStyle(u"a", u"display: list-item; width: auto");
  EXPECT_EQ(document.Size(u"a"), "800x20");

  // One that went into the document without a text has the box of an image.
  document.ById(u"b").SetAttributeWithoutValidation(u"alt", u"abc");
  EXPECT_TRUE(HasImageBox(document, u"b"));
  document.Fail(u"b");
  EXPECT_EQ(document.Size(u"b"), "42.390625x20");
}

// Its box is that of any block container, so it can have generated content.
TEST(ImageAltTextTest, GeneratedContent) {
  const ImageDocument document(
      u"<style>img::before { content: 'xy' }</style>"
      u"<div><img id=a alt=abc></div><div><img id=b src=x></div>");
  EXPECT_EQ(document.Size(u"a"), "59.984375x20");
  EXPECT_EQ(document.Size(u"b"), "0x0");
}

// In a ruby, where all is in lines, the icon does not float.
TEST(ImageAltTextTest, InARuby) {
  const ImageDocument document(
      u"<ruby><img id=a alt=abc></ruby><div><img id=b alt=abc></div>");
  document.Update();
  EXPECT_FALSE(document.ById(u"a", kIcon).GetLayoutObject()->IsFloating());
  EXPECT_TRUE(document.ById(u"b", kIcon).GetLayoutObject()->IsFloating());
}

TEST(ImageAltTextTest, ImageButton) {
  const ImageDocument document(
      u"<div><input id=a type=image alt=abc></div>"
      u"<div><input id=b type=image></div>"
      u"<div><input id=c type=image alt=abc width=100 height=50></div>");
  const auto input = [&document](std::u16string_view id) -> HTMLInputElement& {
    return static_cast<HTMLInputElement&>(document.ById(id));
  };
  for (const std::u16string_view id : {u"a", u"b", u"c"}) {
    SCOPED_TRACE(id);
    EXPECT_TRUE(HasImageBox(document, id));
    // Only a document with a window makes the parts of its inputs before it
    // updates its boxes. Here one has them before its load fails and the others
    // after that.
    if (id == u"a") {
      input(id).EnsureShadowSubtree();
    }
    input(id).EnsureFallbackContent();
    input(id).EnsureShadowSubtree();
    EXPECT_FALSE(HasImageBox(document, id));
  }
  EXPECT_EQ(document.Size(u"a"), "42.390625x20");
  // "Submit".
  EXPECT_EQ(document.Size(u"b"), "68.78125x20");
  // It is no part of its line's text, so its size counts.
  EXPECT_EQ(document.Size(u"c"), "100x50");

  // Its value counts only as the tree is made.
  input(u"b").SetAttributeWithoutValidation(u"value", u"abc");
  EXPECT_EQ(document.Size(u"b"), "68.78125x20");
  input(u"b").SetAttributeWithoutValidation(u"alt", u"abc");
  EXPECT_EQ(document.Size(u"b"), "42.390625x20");

  input(u"c").EnsurePrimaryContent();
  EXPECT_TRUE(HasImageBox(document, u"c"));
  EXPECT_EQ(document.Size(u"c"), "100x50");
}

}  // namespace

}  // namespace mitto
