// The tests of which documents bring their styles up to date for an image: one
// that names none has to pay nothing for it. tests/test_page_style_images.py
// has the tests of what loads.

#include "mitto/dom/style_images.h"

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/auto_reset.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/v8-isolate.h"

#if defined(ADDRESS_SANITIZER)
#include <sanitizer/allocator_interface.h>
#endif

namespace mitto {

namespace {

#if defined(ADDRESS_SANITIZER)
// Whether an allocation of this thread starts a collection, and how many did.
constinit thread_local bool g_collects = false;
constinit thread_local int g_collection_count = 0;

void DidAllocate(const volatile void*, size_t size) {
  // Only the larger ones, such as those of a table that grows, since each
  // collection takes a while.
  if (g_collects && size >= 1024) {
    const base::AutoReset<bool> reset(&g_collects, false);
    ++g_collection_count;
    v8::Isolate::GetCurrent()->LowMemoryNotification();
  }
}

void WillFree(const volatile void*) {}
#endif

// Has the C++ heap collected in the midst of whatever runs meanwhile, which
// finds an object that nothing traces there. Only ASan tells of allocations.
class ScopedCollectionsAtAllocations {
  STACK_ALLOCATED();

 public:
  ScopedCollectionsAtAllocations() {
#if defined(ADDRESS_SANITIZER)
    static const int hook_count =
        __sanitizer_install_malloc_and_free_hooks(&DidAllocate, &WillFree);
    EXPECT_TRUE(hook_count > 0);
    g_collection_count = 0;
    g_collects = true;
#endif
  }
  ~ScopedCollectionsAtAllocations() {
#if defined(ADDRESS_SANITIZER)
    g_collects = false;
    EXPECT_TRUE(g_collection_count > 0);
#endif
  }
  ScopedCollectionsAtAllocations(const ScopedCollectionsAtAllocations&) =
      delete;
  ScopedCollectionsAtAllocations& operator=(
      const ScopedCollectionsAtAllocations&) = delete;
};

// A paragraph whose style names `count` images, by URLs that do not resolve, so
// that nothing asks for them.
std::u16string ParagraphWithImages(std::u16string_view id, int count) {
  std::u16string images;
  for (int i = 0; i < count; ++i) {
    images += base::StrCat({i == 0 ? u"" : u", ", u"url(http://a:b:c/", id,
                            base::NumberToString16(i), u")"});
  }
  return base::StrCat(
      {u"<p id=", id, u" style='background-image: ", images, u"'>x</p>"});
}

}  // namespace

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
      {u"<svg><g filter=' url(#f) ' mask='url(\"#m\")'/></svg>", false},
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
      {u"<style>@property --a { syntax: '<url>'; inherits: false;"
       u" initial-value: url(a.png) }</style>",
       true},
      {u"<p style='background: url(a.png)'>x</p>", true},
      {u"<body background=a.png>", true},
      {u"<table background=a.png></table>", true},
      {u"<svg><g filter='url(a.svg#f)'/></svg>", true},
      {u"<svg><g cursor='url(a.png), auto'/></svg>", true},
      {u"<svg><g cursor='URL(a.png), auto'/></svg>", true},
      {u"<svg><g cursor='image-set(\"a.png\" 1x), auto'/></svg>", true},
      {u"<svg><g filter='url(#f) url(a.svg#f)'/></svg>", true},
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

// An update that registers what an @property rule declares reads the initial
// value again, whose sheet named it.
TEST(StyleImagesTest, PropertyRulesNameNoneAgain) {
  const StyledDocument document(
      u"<style>@property --a { syntax: '<image>'; inherits: false;"
      u" initial-value: url(a.png) } p { background: var(--a) }</style>"
      u"<p id=e>x</p>");
  const scoped_refptr<CssImageNames> names = document->StyleImageNames();
  EXPECT_TRUE(names->HasNewNames());
  names->ForgetNewNames();
  EXPECT_TRUE(document.StyleOf(u"e").BackgroundLayers().Layers()[0].image);
  EXPECT_FALSE(names->HasNewNames());
}

// CSS.registerProperty() reads its initial value in the context of the
// document, and no declaration of the property need name the image.
TEST(StyleImagesTest, RegisteredInitialValuesNameImages) {
  struct Case {
    const char16_t* syntax;
    const char16_t* initial_value;
    bool names_image;
  };
  static constexpr Case kCases[] = {
      {u"<image>", u"url(a.png)", true},
      {u"<url>", u"url(a.png)", true},
      {u"<url>+", u"url(a.png) url(b.png)", true},
      {u"*", u"url(a.png)", true},
      {u"<image>", u"linear-gradient(red, blue)", false},
      {u"<length>", u"1px", false},
      {u"<url> | none", u"none", false},
      {u"*", u"red", false},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(std::u16string_view(test.syntax));
    const StyledDocument document(u"<p>x</p>");
    const scoped_refptr<const CssParserContext> context =
        document->ElementSheetParserContext();
    const std::optional<CssSyntaxDefinition> syntax =
        CssSyntaxDefinition::FromString(test.syntax, context->features());
    ASSERT_TRUE(syntax);
    CssParserLocalContext local_context(CssPropertyName(u"--a"),
                                        CssPropertyId::kInvalid);
    EXPECT_TRUE(syntax->Parse(test.initial_value, *context, local_context));
    EXPECT_EQ(document->NamesStyleImages(), test.names_image);
  }
}

// 256 images are enough for a look at which of them are still used. Those that
// are stay known, even if the C++ heap is collected amid the look.
TEST(StyleImagesTest, KeepsUsedImages) {
  const StyledDocument document(base::StrCat(
      {ParagraphWithImages(u"gone", 100), ParagraphWithImages(u"kept", 155),
       ParagraphWithImages(u"last", 1)}));
  StyleImages& images = document->EnsureStyleImages();
  const auto add = [&document, &images](std::u16string_view id) {
    images.Add(document.ById(id), kPseudoIdNone, document.StyleOf(id));
  };
  add(u"gone");
  add(u"kept");
  images.Load();
  EXPECT_FALSE(images.NamesNew(document.StyleOf(u"gone")));
  EXPECT_FALSE(images.NamesNew(document.StyleOf(u"kept")));
  document.ById(u"gone").SetAttributeWithoutValidation(u"style", u"");
  document.StyleOf(u"gone");

  add(u"last");
  {
    const ScopedCollectionsAtAllocations collections;
    images.Load();
  }
  EXPECT_FALSE(images.NamesNew(document.StyleOf(u"kept")));
  EXPECT_FALSE(images.NamesNew(document.StyleOf(u"last")));
  v8::Isolate::GetCurrent()->LowMemoryNotification();
  EXPECT_FALSE(images.NamesNew(document.StyleOf(u"kept")));
}

}  // namespace mitto
