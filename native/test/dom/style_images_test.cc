// The tests of which documents bring their styles up to date for an image: one
// that names none has to pay nothing for it. tests/test_page_style_images.py
// has the tests of what loads.

#include "mitto/dom/style_images.h"

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/style/computed_style.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"

namespace mitto {

TEST(StyleImagesTest, NamesImages) {
  struct Case {
    const char16_t* markup;
    bool names_image;
  };
  static constexpr Case kCases[] = {
      {u"<p>x</p>", false},
      {u"<style>p { color: red; background: blue }</style>", false},
      {u"<style>p { background: linear-gradient(red, blue) }</style>", false},
      {u"<style>p { --a: 1px; width: var(--a) }</style>", false},
      {u"<style>p { filter: url(#f) blur(1px) }</style>", false},
      {u"<style>p { clip-path: url(a.svg#f); fill: url(a.svg#f) }</style>",
       false},
      {u"<p style='color: red'>x</p>", false},
      {u"<img src=a.png>", false},
      {u"<svg><g filter='url(#f)' mask='none' cursor='auto'/></svg>", false},
      {u"<svg background=a.png></svg>", false},

      {u"<style>p { background: url(a.png) }</style>", true},
      {u"<style>p { background-image: image-set('a.png' 1x) }</style>", true},
      {u"<style>p { cursor: url(a.png), auto }</style>", true},
      {u"<style>p::before { content: url(a.png) }</style>", true},
      {u"<style>p { filter: url(a.svg#f) }</style>", true},
      {u"<style>p { --a: url(a.png) }</style>", true},
      {u"<style>p { --a: url('a.png') }</style>", true},
      {u"<style>p { background: var(--a, url(a.png)) }</style>", true},
      {u"<style>@media print { p { background: url(a.png) } }</style>", true},
      {u"<p style='background: url(a.png)'>x</p>", true},
      {u"<body background=a.png>", true},
      {u"<table background=a.png></table>", true},
      {u"<svg><g filter='url(a.svg#f)'/></svg>", true},
      {u"<svg><g cursor='url(a.png), auto'/></svg>", true},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(std::u16string_view(test.markup));
    const StyledDocument document(test.markup);
    EXPECT_EQ(document->NamesStyleImages(), test.names_image);
  }
}

// What a var() stands for was named already, so that no style asks for another
// update.
TEST(StyleImagesTest, StylesNameNone) {
  const StyledDocument document(
      u"<style>:root { --a: url(a.png) } p { background: var(--a) }</style>"
      u"<p id=e>x</p>");
  const scoped_refptr<CssImageNames> names = document->StyleImageNames();
  EXPECT_TRUE(names->HasNewNames());
  names->ForgetNewNames();
  EXPECT_TRUE(document.StyleOf(u"e").BackgroundLayers().Layers()[0].image);
  EXPECT_FALSE(names->HasNewNames());
  EXPECT_TRUE(names->HasNames());

  document.ById(u"e").SetAttributeWithoutValidation(
      u"style", u"cursor: url(b.png), auto");
  EXPECT_TRUE(names->HasNewNames());
}

}  // namespace mitto
