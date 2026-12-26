// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cases of Blink's tests of the faces of a family, as rules of a document,
// and tests of when a document's faces change with its rules.
//
// Upstream: third_party/blink/renderer/core/css/font_face_cache_test.cc

#include "mitto/dom/font_face_cache.h"

#include <stddef.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/css_segmented_font_face.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/style_engine.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_selection_types.h"
#include "mitto/fonts/font_selector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_font.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/common.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/testing.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

using fonts::FontSelectionCapabilities;
using fonts::FontSelectionRequest;
using fonts::FontSelectionValue;

constexpr FontSelectionRequest RequestFor(double width,
                                          double slope,
                                          double weight) {
  return {.weight = FontSelectionValue(weight),
          .width = FontSelectionValue(width),
          .slope = FontSelectionValue(slope)};
}

// A rule of the family Test with more descriptors.
std::u16string Face(std::u16string_view descriptors) {
  return base::StrCat({u"@font-face { font-family: Test; src: local(Arial); ",
                       descriptors, u" }"});
}

// The families of the document's rules as they are now.
std::vector<std::u16string> FamiliesIn(const StyledDocument& document) {
  document.Engine().UpdateVersion();
  const HeapVector<FontFace>& font_faces =
      document.Engine().GetFontFaceCache().CssConnectedFontFaces();
  std::vector<std::u16string> families;
  for (size_t i = 0; i < font_faces.size(); ++i) {
    families.push_back(font_faces[i]->FamilyNameUnquoted());
  }
  return families;
}

FontFace& FirstFaceIn(const StyledDocument& document) {
  document.Engine().UpdateVersion();
  return *document.Engine().GetFontFaceCache().CssConnectedFontFaces()[0];
}

// The families of the document's faces that some text has asked for, in the
// order of their rules.
std::vector<std::u16string> AskedFamiliesIn(const StyledDocument& document) {
  const HeapVector<FontFace>& font_faces =
      document.Engine().GetFontFaceCache().CssConnectedFontFaces();
  std::vector<std::u16string> families;
  for (size_t i = 0; i < font_faces.size(); ++i) {
    if (font_faces[i]->GetLoadStatus() != FontFace::LoadStatus::kUnloaded) {
      families.push_back(font_faces[i]->FamilyNameUnquoted());
    }
  }
  return families;
}

// Document::UpdateStyleAndLayoutTree() where styles go by layout.
void UpdateWithLayout(BoxTree& tree) {
  tree.Update();
  tree.Layout(PhysicalSize(LayoutUnit(800), LayoutUnit(600)));
  tree.LoadImages();
}

bool HasFonts(const ComputedStyle& style) {
  return style.GetFont()->GetFont().HasValidFallbackList();
}

// A precise collection, for which only the heap and its persistent handles keep
// objects alive, and no pointer that is left on the stack.
void CollectGarbage() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const cppgc::testing::OverrideEmbedderStackStateScope no_stack(
      isolate->GetCppHeap()->GetHeapHandle(),
      cppgc::EmbedderStackState::kNoHeapPointers);
  isolate->LowMemoryNotification();
}

}  // namespace

// Of SimpleWidthMatch, SimpleWeightMatch, WidthRangeMatching,
// WidthRangeMatchingBetween400500, StretchRangeMatching and
// ObliqueRangeMatching.
TEST(FontFaceCacheTest, Matching) {
  struct Range {
    double minimum;
    double maximum;
  };
  struct Case {
    std::vector<std::u16string_view> faces;
    FontSelectionRequest request;
    Range width;
    Range slope;
    Range weight;
  };
  const Case cases[] = {
      {{u"font-stretch: ultra-expanded; font-weight: 400",
        u"font-stretch: condensed; font-weight: 400"},
       RequestFor(75, 0, 400),
       {75, 75},
       {0, 0},
       {400, 400}},
      {{u"font-weight: 900", u"font-weight: 100"},
       RequestFor(100, 0, 700),
       {100, 100},
       {0, 0},
       {900, 900}},
      {{u"font-weight: 700 800", u"font-weight: 100 200"},
       RequestFor(100, 0, 700),
       {100, 100},
       {0, 0},
       {700, 800}},
      {{u"font-weight: 600 610"},
       RequestFor(100, 0, 450),
       {100, 100},
       {0, 0},
       {600, 610}},
      {{u"font-weight: 600 610", u"font-weight: 415 425"},
       RequestFor(100, 0, 450),
       {100, 100},
       {0, 0},
       {415, 425}},
      {{u"font-weight: 600 610", u"font-weight: 415 425",
        u"font-weight: 475 485"},
       RequestFor(100, 0, 450),
       {100, 100},
       {0, 0},
       {475, 485}},
      {{u"font-stretch: 65% 70%", u"font-stretch: 110% 120%"},
       RequestFor(105, 0, 400),
       {110, 120},
       {0, 0},
       {400, 400}},
      {{u"font-style: oblique 30deg 35deg", u"font-style: oblique 5deg 10deg"},
       RequestFor(100, 14, 400),
       {100, 100},
       {30, 35},
       {400, 400}},
  };
  for (const Case& test : cases) {
    std::u16string rules;
    for (const std::u16string_view descriptors : test.faces) {
      rules += Face(descriptors);
    }
    SCOPED_TRACE(rules);
    const StyledDocument document(
        base::StrCat({u"<style>", rules, u"</style>"}));
    EXPECT_EQ(FamiliesIn(document).size(), test.faces.size());
    CssSegmentedFontFace* const faces =
        document.Engine().GetFontFaceCache().Get(test.request, u"Test");
    ASSERT_TRUE(faces);
    const FontSelectionCapabilities& capabilities =
        faces->GetFontSelectionCapabilities();
    EXPECT_EQ(capabilities.width.minimum.value(), test.width.minimum);
    EXPECT_EQ(capabilities.width.maximum.value(), test.width.maximum);
    EXPECT_EQ(capabilities.slope.minimum.value(), test.slope.minimum);
    EXPECT_EQ(capabilities.slope.maximum.value(), test.slope.maximum);
    EXPECT_EQ(capabilities.weight.minimum.value(), test.weight.minimum);
    EXPECT_EQ(capabilities.weight.maximum.value(), test.weight.maximum);
  }
}

// What a page can see of it, css/css-font-loading in tests/wpt/wpt tests: the
// faces of the rules that apply, in their order.
TEST(FontFaceCacheTest, FacesOfRules) {
  const StyledDocument document(
      u"<style>@font-face { font-family: A; src: local(Arial) }"
      u" @font-face { font-family: 'no source' }"
      u" @font-face { src: local(Arial) }"
      u" @media print { @font-face { font-family: B; src: local(Arial) } }"
      u" @media screen { @font-face { font-family: C; src: url(c.woff) } }"
      u"</style>"
      u"<div><template shadowrootmode=open><style>"
      u"@font-face { font-family: D; src: local(Arial) }</style>"
      u"</template></div>"
      u"<style id=last></style><div id=end></div>");
  const std::vector<std::u16string> first = {u"A", u"C"};
  EXPECT_EQ(FamiliesIn(document), first);
  FontFace& face = FirstFaceIn(document);

  // A sheet after all others leaves the faces that are there.
  Element& style = *document->CreateElement(html_names::kXhtmlNamespace,
                                            std::nullopt, u"style");
  style.SetTextContent(u"@font-face { font-family: E; src: local(Arial) }");
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  document.ById(u"end").AppendChild(&style, exception_state);
  const std::vector<std::u16string> second = {u"A", u"C", u"E"};
  EXPECT_EQ(FamiliesIn(document), second);
  EXPECT_EQ(&FirstFaceIn(document), &face);

  // So does a change of a sheet without a face.
  document.ById(u"last").SetTextContent(u"p { color: red }");
  EXPECT_EQ(FamiliesIn(document), second);
  EXPECT_EQ(&FirstFaceIn(document), &face);

  // Any other makes them all anew.
  document.ById(u"last").SetTextContent(
      u"@font-face { font-family: F; src: local(Arial) }");
  const std::vector<std::u16string> third = {u"A", u"C", u"F", u"E"};
  EXPECT_EQ(FamiliesIn(document), third);
  EXPECT_TRUE(&FirstFaceIn(document) != &face);

  style.Remove(exception_state);
  document.ById(u"last").SetTextContent(u"");
  EXPECT_EQ(FamiliesIn(document), first);
}

// The cache holds the faces of its rules and what styles have asked for, and
// lets go of both with the rules.
TEST(FontFaceCacheTest, Collection) {
  const StyledDocument document(
      base::StrCat({u"<style id=style>", Face(u"font-weight: 400"),
                    Face(u"font-weight: 700"), u"</style>"}));
  document.Engine().UpdateVersion();
  FontFaceCache& cache = document.Engine().GetFontFaceCache();
  const cppgc::WeakPersistent<FontFace> face(cache.CssConnectedFontFaces()[0]);
  const cppgc::WeakPersistent<CssSegmentedFontFace> normal(
      cache.Get(RequestFor(100, 0, 400), u"Test"));
  const cppgc::WeakPersistent<CssSegmentedFontFace> bold(
      cache.Get(RequestFor(100, 0, 700), u"Test"));
  EXPECT_TRUE(normal != bold);
  CollectGarbage();
  EXPECT_TRUE(face);
  EXPECT_TRUE(normal);
  EXPECT_TRUE(bold);
  EXPECT_TRUE(cache.Get(RequestFor(100, 0, 400), u"test") == normal.Get());
  EXPECT_TRUE(cache.Get(RequestFor(100, 0, 700), u"test") == bold.Get());

  document.ById(u"style").SetTextContent(u"");
  document.Engine().UpdateVersion();
  EXPECT_TRUE(cache.IsEmpty());
  CollectGarbage();
  EXPECT_FALSE(face);
  EXPECT_FALSE(normal);
  EXPECT_FALSE(bold);
}

// A document without a face pays nothing: no change of its rules looks for the
// fonts of a style again.
TEST(FontFaceCacheTest, DocumentWithoutFaces) {
  const StyledDocument document(
      u"<p id=target>x</p><style id=style>b { color: red }</style>");
  const ComputedStyle& style = document.StyleOf(u"target");
  style.GetFont()->GetFont().EnsureFontFallbackList();
  document.ById(u"style").SetTextContent(u"i { color: red }");
  document.Engine().UpdateVersion();
  EXPECT_TRUE(document.Engine().GetFontFaceCache().IsEmpty());
  EXPECT_TRUE(HasFonts(style));

  document.ById(u"style").SetTextContent(Face(u""));
  document.Engine().UpdateVersion();
  EXPECT_FALSE(document.Engine().GetFontFaceCache().IsEmpty());
  EXPECT_FALSE(HasFonts(style));
}

// Nor does the box of a text look for its fonts before layout needs them.
TEST(FontFaceCacheTest, TextWithoutFaces) {
  const StyledDocument document(u"<p id=target>x</p><style id=style></style>");
  const ComputedStyle& style = document.StyleOf(u"target");
  style.GetFont()->GetFont().WillUseFontData(u"x");
  EXPECT_FALSE(HasFonts(style));

  document.ById(u"style").SetTextContent(Face(u""));
  document.Engine().UpdateVersion();
  style.GetFont()->GetFont().WillUseFontData(u"x");
  EXPECT_TRUE(HasFonts(style));
}

// Blink makes the styles in a size container once layout has given it its size.
// So the font that another size would give a text does not load.
TEST(FontFaceCacheTest, TextsWaitForSizesOfContainers) {
  using Families = std::vector<std::u16string>;
  struct Case {
    std::u16string_view container;
    Families families;
  };
  const Case kCases[] = {
      {u"container-type: inline-size; width: 200px",
       {u"Same", u"Wide", u"WideBefore"}},
      {u"container-type: size; width: 200px",
       {u"Same", u"Wide", u"WideBefore"}},
      {u"container-type: inline-size; width: 50px",
       {u"Same", u"Narrow", u"NarrowBefore"}},
      {u"container-type: inline-size; display: inline",
       {u"Same", u"Narrow", u"NarrowBefore"}},
      {u"width: 200px", {u"Same", u"Narrow", u"NarrowBefore"}},
  };
  std::u16string faces;
  for (const std::u16string_view family :
       {u"Same", u"Narrow", u"NarrowBefore", u"Wide", u"WideBefore"}) {
    base::StrAppend(&faces, {u"@font-face { font-family: ", family,
                             u"; src: local(Arial) }"});
  }
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.container);
    const StyledDocument document(base::StrCat(
        {u"<!DOCTYPE html><style>", faces,
         u".s { font-family: Same } .e { font-family: Narrow }"
         u"#c::before { content: 'x'; font-family: NarrowBefore }"
         u"@container (min-width: 100px) { .e { font-family: Wide }"
         u" #c::before { font-family: WideBefore } }</style><div id=c style='",
         test.container, u"'><p class=s>x</p><p class=e>x</p></div>"}));
    const cppgc::Persistent<BoxTree> tree =
        bindings::MakeGarbageCollected<BoxTree>(*document, document.Engine());
    UpdateWithLayout(*tree);
    EXPECT_EQ(AskedFamiliesIn(document), test.families);

    // The fonts of another size load with that size.
    document.ById(u"c").SetAttributeWithoutValidation(
        u"style", u"container-type: inline-size; width: 60px");
    UpdateWithLayout(*tree);
    document.ById(u"c").SetAttributeWithoutValidation(
        u"style", u"container-type: inline-size; width: 160px");
    UpdateWithLayout(*tree);
    EXPECT_EQ(AskedFamiliesIn(document),
              (Families{u"Same", u"Narrow", u"NarrowBefore", u"Wide",
                        u"WideBefore"}));
  }
}

// A text in a container in another one waits for the size of both, and so does
// one that is shown in the top layer.
TEST(FontFaceCacheTest, TextsWaitForSizesOfNestedContainers) {
  std::u16string faces;
  for (const std::u16string_view family :
       {u"None", u"Small", u"Large", u"TopNone", u"TopLarge"}) {
    base::StrAppend(&faces, {u"@font-face { font-family: ", family,
                             u"; src: local(Arial) }"});
  }
  const StyledDocument document(base::StrCat(
      {u"<!DOCTYPE html><style>", faces,
       u".c { container-type: inline-size } #i { width: 50px }"
       u".e { font-family: None } dialog { font-family: TopNone }"
       u"@container (min-width: 40px) { .e { font-family: Small } }"
       u"@container (min-width: 100px) { #i { width: 90px } }"
       u"@container (min-width: 80px) {"
       u" .e { font-family: Large } dialog { font-family: TopLarge } }"
       u"</style><div class=c style='width: 200px'><div class=c id=i>"
       u"<p class=e>x</p><dialog id=d>x</dialog></div></div>"}));
  // What showModal() does to the boxes, which needs a window itself.
  auto& dialog = static_cast<HTMLDialogElement&>(document.ById(u"d"));
  dialog.SetAttributeWithoutValidation(u"open", std::u16string());
  dialog.SetIsModal(true);
  const cppgc::Persistent<BoxTree> tree =
      bindings::MakeGarbageCollected<BoxTree>(*document, document.Engine());
  UpdateWithLayout(*tree);
  EXPECT_EQ(AskedFamiliesIn(document),
            (std::vector<std::u16string>{u"Large", u"TopLarge"}));
}

// Only a document whose faces name a font takes layout for them.
TEST(FontFaceCacheTest, NamesFontSources) {
  struct Case {
    std::u16string_view markup;
    bool names_source;
  };
  static constexpr Case kCases[] = {
      {u"<p>x</p>", false},
      {u"<style>p { font: 10px Test; background: url(a.ttf) }</style>", false},
      {u"<style>@font-face { font-family: Test }</style>", false},
      {u"<style>@import url(a.css); @namespace url(a)</style>", false},
      {u"<style>@font-face { font-family: Test; src: url(a.ttf) }</style>",
       true},
      {u"<style>@font-face { font-family: Test; src: local(x) }</style>", true},
      {u"<style>@media print { @font-face { src: url(a.ttf) } }</style>", true},
  };
  for (const Case& test : kCases) {
    SCOPED_TRACE(test.markup);
    EXPECT_EQ(StyledDocument(test.markup)->NamesFontSources(),
              test.names_source);
  }
}

// Node::MarkSubtreeNeedsStyleRecalcForFontUpdates(): another font is another
// style only where a length or font-size-adjust goes by its metrics.
TEST(FontFaceCacheTest, StylesThatGoByTheFont) {
  const StyledDocument document(
      u"<style>#before::before { content: 'x'; width: 1ch }</style>"
      u"<p id=px style='width: 1px; line-height: 1em'>x</p>"
      u"<p id=ex style='width: 1ex'>x</p>"
      u"<p id=lh style='width: calc(1px + 1lh)'>x</p>"
      u"<p id=adjust style='font-size-adjust: 0.5'>x</p>"
      u"<p id=before>x</p>");
  struct Case {
    std::u16string_view id;
    bool is_new;
  };
  static constexpr auto kCases = std::to_array<Case>({{u"px", false},
                                                      {u"ex", true},
                                                      {u"lh", true},
                                                      {u"adjust", true},
                                                      {u"before", true}});
  std::vector<scoped_refptr<const ComputedStyle>> styles;
  for (const Case& test : kCases) {
    Element& element = document.ById(test.id);
    styles.emplace_back(&document.StyleOf(element));
    document.Engine().EnsurePseudoElementStyle(element, kPseudoIdBefore, {});
  }
  document.Engine().FontsNeedUpdate(
      fonts::FontInvalidationReason::kFontFaceLoaded);
  for (size_t i = 0; i < styles.size(); ++i) {
    SCOPED_TRACE(kCases[i].id);
    EXPECT_EQ(&document.StyleOf(kCases[i].id) != styles[i].get(),
              kCases[i].is_new);
  }
}

}  // namespace mitto
