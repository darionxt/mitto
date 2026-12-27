// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The styles of a document's elements: which rules reach an element from which
// sheets and trees, what the user agent's sheets give it, and what brings a
// style up to date. Blink's own cases are here as far as a computed style shows
// them, without those of what its style invalidation leaves alone, of use
// counters, animations, pseudo-elements, container queries and anchors.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver_test.cc
// Upstream: third_party/blink/renderer/core/css/style_engine_test.cc

#include "mitto/dom/style_engine.h"

#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/color.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/property_registration.h"
#include "mitto/css/property_registry.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_initial_data.h"
#include "mitto/test/dom/styled_document.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/size_f.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr std::u16string_view kDoctype = u"<!DOCTYPE html>";

Color ColorOf(const ComputedStyle& style) {
  return style.GetCurrentColor();
}

Color Rgb(int red, int green, int blue) {
  return Color::FromRGB(red, green, blue);
}

float FontSize(const ComputedStyle& style) {
  return style.GetFontDescription().computed_size;
}

// Those of a custom property.
std::string TokensOf(const ComputedStyle& style, std::u16string_view name) {
  const CssVariableData* const data = style.GetVariableData(name);
  return data ? base::UTF16ToUTF8(data->Serialize()) : "none";
}

void Remove(Element& element) {
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  element.Remove(exception_state);
}

}  // namespace

// Which rules win.

TEST(StyleEngineTest, NoCascadeLayers) {
  const StyledDocument document(
      u"<style>#a { color: green; } .b { color: red; font-size: 20px; }</style>"
      u"<div id=a class=b></div>");
  const ComputedStyle& style = document.StyleOf(u"a");
  EXPECT_EQ(ColorOf(style), Rgb(0, 128, 0));
  EXPECT_EQ(FontSize(style), 20);
  EXPECT_EQ(style.Display(), EDisplay::kBlock);
}

TEST(StyleEngineTest, CascadeLayersInDifferentSheets) {
  const StyledDocument document(
      u"<style>@layer foo, bar; @layer bar { .b { color: green; } }</style>"
      u"<style>@layer foo { #a { color: red; font-size: 20px; } }</style>"
      u"<div id=a class=b style='font-weight: 700'></div>");
  const ComputedStyle& style = document.StyleOf(u"a");
  EXPECT_EQ(ColorOf(style), Rgb(0, 128, 0));
  EXPECT_EQ(FontSize(style), 20);
  EXPECT_EQ(style.GetFontDescription().weight.value(), 700);
}

TEST(StyleEngineTest, CascadeLayersInDifferentTreeScopes) {
  const StyledDocument document(
      u"<style>@layer foo { #host { color: green; } }</style>"
      u"<div id=host><template shadowrootmode=open><style>"
      u"@layer bar { :host { color: red; font-size: 20px; } }"
      u":host { text-indent: 7px !important; }"
      u"</style></template></div>"
      u"<style>#host { text-indent: 9px !important; }</style>");
  const ComputedStyle& style = document.StyleOf(u"host");
  EXPECT_EQ(ColorOf(style), Rgb(0, 128, 0));
  EXPECT_EQ(FontSize(style), 20);
  // What is important goes the other way round.
  EXPECT_EQ(style.TextIndent().Pixels(), 7);
}

TEST(StyleEngineTest, CascadeLayersAfterModifyingAnotherSheet) {
  const StyledDocument document(
      u"<style>@layer { #target { color: red; font-size: 30px; } }</style>"
      u"<style id=addrule></style><div id=target></div>");
  EXPECT_EQ(FontSize(document.StyleOf(u"target")), 30);

  document.ById(u"addrule").SetTextContent(u"#target { font-size: 10px; }");
  EXPECT_EQ(FontSize(document.StyleOf(u"target")), 10);
  EXPECT_EQ(ColorOf(document.StyleOf(u"target")), Rgb(255, 0, 0));
}

TEST(StyleEngineTest, CascadeLayersAddLayersWithImportantDeclarations) {
  const StyledDocument document(
      u"<style id=addrule></style><div id=target></div>");
  EXPECT_EQ(FontSize(document.StyleOf(u"target")), 16);

  document.ById(u"addrule")
      .SetTextContent(
          u"@layer { #target { font-size: 20px !important; } }"
          u"@layer { #target { font-size: 10px !important; } }");
  EXPECT_EQ(FontSize(document.StyleOf(u"target")), 20);
}

TEST(StyleEngineTest, CascadeLayersSheetsRemoved) {
  const StyledDocument document(
      u"<style id=sheet>@layer bar, foo; @layer foo { #host { width: 1px; } }"
      u"@layer bar { #host { width: 2px; } }</style>"
      u"<style>@layer foo { #host { height: 1px; } }"
      u"@layer bar { #host { height: 2px; } }</style>"
      u"<div id=host></div>");
  EXPECT_EQ(document.StyleOf(u"host").Width().Pixels(), 1);
  EXPECT_EQ(document.StyleOf(u"host").Height().Pixels(), 1);

  Remove(document.ById(u"sheet"));
  EXPECT_TRUE(document.StyleOf(u"host").Width().IsAuto());
  EXPECT_EQ(document.StyleOf(u"host").Height().Pixels(), 2);
}

TEST(StyleEngineTest, TreeScopedReferences) {
  const StyledDocument document(
      u"<style>#host { color: green }</style>"
      u"<div id=host><template shadowrootmode=open><style>"
      u"::slotted(span) { color: blue; width: 2px }"
      u":host { color: red; width: 1px }</style>"
      u"<div id=inner><template shadowrootmode=open><style>"
      u"::slotted(slot) { height: 4px }"
      u"::slotted(span) { color: red; height: 3px }</style>"
      u"<slot></slot></template><slot id=slot></slot></div></template>"
      u"<span id=slotted></span></div>");
  EXPECT_EQ(ColorOf(document.StyleOf(u"host")), Rgb(0, 128, 0));
  EXPECT_EQ(document.StyleOf(u"host").Width().Pixels(), 1);

  // The outer tree's rule wins over the inner one's.
  const ComputedStyle& slotted = document.StyleOf(u"slotted");
  EXPECT_EQ(ColorOf(slotted), Rgb(0, 0, 255));
  EXPECT_EQ(slotted.Width().Pixels(), 2);
  EXPECT_EQ(slotted.Height().Pixels(), 3);
  // A slot that is assigned to another is not among what that one has.
  EXPECT_TRUE(
      document.StyleOf(document.ById(u"host", u"slot")).Height().IsAuto());
}

TEST(StyleEngineTest, Parts) {
  const StyledDocument document(
      u"<style>#outer::part(shown) { color: green; width: 1px }"
      u"#outer::part(hidden) { height: 1px }</style>"
      u"<div id=outer><template shadowrootmode=open>"
      u"<style>:host::part(own) { width: 3px; height: 3px }"
      u"#target { width: 2px; color: red }</style>"
      u"<p id=target part='shown own'></p>"
      u"<div id=inner exportparts='deep: shown'>"
      u"</div></template></div>");
  const ComputedStyle& style =
      document.StyleOf(document.ById(u"outer", u"target"));
  EXPECT_EQ(ColorOf(style), Rgb(0, 128, 0));
  EXPECT_EQ(style.Width().Pixels(), 1);
  EXPECT_EQ(style.Height().Pixels(), 3);
}

TEST(StyleEngineTest, StyleAttribute) {
  const StyledDocument document(
      u"<style>#target { width: 1px; height: 1px !important }</style>"
      u"<div id=target style='width: 2px; height: 2px'></div>");
  EXPECT_EQ(document.StyleOf(u"target").Width().Pixels(), 2);
  EXPECT_EQ(document.StyleOf(u"target").Height().Pixels(), 1);

  Element& target = document.ById(u"target");
  target.SetAttributeWithoutValidation(u"style", u"width: 3px");
  EXPECT_EQ(document.StyleOf(u"target").Width().Pixels(), 3);
  target.RemoveAttribute(u"style");
  EXPECT_EQ(document.StyleOf(u"target").Width().Pixels(), 1);
}

// What the user agent's sheets give.

TEST(StyleEngineTest, UserAgentSheets) {
  const StyledDocument document(base::StrCat(
      {kDoctype,
       u"<body id=body><h1 id=h1></h1><b id=b></b>"
       u"<ul id=ul><li id=li></li></ul><a id=link href=/></a><a id=a></a>"
       u"<table id=table><tr id=tr><td id=td></td></tr></table>"
       u"<script id=script></script><input id=input><code id=code></code>"
       u"<svg id=svg><text id=text></text></svg><math id=math></math>"}));
  EXPECT_EQ(document.RootStyle().Display(), EDisplay::kBlock);
  EXPECT_EQ(document.StyleOf(u"body").MarginLeft().Pixels(), 8);
  EXPECT_EQ(FontSize(document.StyleOf(u"body")), 16);

  const ComputedStyle& h1 = document.StyleOf(u"h1");
  EXPECT_EQ(FontSize(h1), 32);
  EXPECT_EQ(h1.GetFontDescription().weight.value(), 700);
  EXPECT_EQ(h1.MarginTop().Pixels(), 21.44f);
  EXPECT_EQ(document.StyleOf(u"b").GetFontDescription().weight.value(), 700);
  EXPECT_EQ(document.StyleOf(u"b").Display(), EDisplay::kInline);

  EXPECT_EQ(document.StyleOf(u"ul").PaddingLeft().Pixels(), 40);
  EXPECT_EQ(document.StyleOf(u"li").Display(), EDisplay::kListItem);

  EXPECT_EQ(ColorOf(document.StyleOf(u"link")), Rgb(0, 0, 238));
  EXPECT_EQ(document.StyleOf(u"link").InsideLink(),
            EInsideLink::kInsideUnvisitedLink);
  EXPECT_EQ(ColorOf(document.StyleOf(u"a")), Rgb(0, 0, 0));

  EXPECT_EQ(document.StyleOf(u"table").Display(), EDisplay::kTable);
  EXPECT_EQ(document.StyleOf(u"tr").Display(), EDisplay::kTableRow);
  EXPECT_EQ(document.StyleOf(u"td").Display(), EDisplay::kTableCell);
  EXPECT_EQ(document.StyleOf(u"td").VerticalAlign(), EVerticalAlign::kMiddle);

  EXPECT_EQ(document.StyleOf(u"script").Display(), EDisplay::kNone);
  EXPECT_EQ(document.StyleOf(u"input").Display(), EDisplay::kInlineBlock);
  EXPECT_EQ(FontSize(document.StyleOf(u"code")), 13);
  EXPECT_EQ(document.StyleOf(u"svg").OverflowX(), EOverflow::kHidden);
  EXPECT_EQ(document.StyleOf(u"text").Display(), EDisplay::kBlock);
  EXPECT_EQ(document.StyleOf(u"math").Display(), EDisplay::kMath);
}

TEST(StyleEngineTest, QuirksMode) {
  constexpr std::u16string_view kMarkup =
      u"<body style='color: red; font-size: 30px'><table id=table></table>"
      u"<style>.UPPER { width: 5 }</style><p id=p class=upper></p>";
  const StyledDocument quirks(kMarkup);
  EXPECT_EQ(FontSize(quirks.StyleOf(u"table")), 16);
  EXPECT_EQ(ColorOf(quirks.StyleOf(u"table")), Rgb(255, 0, 0));
  EXPECT_EQ(quirks.StyleOf(u"p").Width().Pixels(), 5);

  const StyledDocument standards(base::StrCat({kDoctype, kMarkup}));
  EXPECT_EQ(FontSize(standards.StyleOf(u"table")), 30);
  EXPECT_TRUE(standards.StyleOf(u"p").Width().IsAuto());
}

// A table takes the color of the last body that got a style before it, and all
// styles are renewed in the order of the document.
TEST(StyleEngineTest, BodiesOfQuirksMode) {
  const StyledDocument document(u"<body id=first style='color: red'>");
  Element& root = *document->DocumentElement();
  const cppgc::Persistent<Element> first(&document.ById(u"first"));
  const auto insert = [&](Element& element, Node* next) {
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    root.InsertBefore(&element, next, exception_state);
    EXPECT_FALSE(exception_state.HadException());
  };
  const auto create = [&](std::u16string_view name) {
    return cppgc::Persistent<Element>(document->CreateElement(
        html_names::kXhtmlNamespace, std::nullopt, std::u16string(name)));
  };
  const cppgc::Persistent<Element> table = create(u"table");
  insert(*table, nullptr);
  const cppgc::Persistent<Element> second = create(u"body");
  second->SetAttributeWithoutValidation(u"style", u"color: green");
  insert(*second, nullptr);

  EXPECT_EQ(ColorOf(document.StyleOf(*table)), Rgb(255, 0, 0));
  // The table is before the second body, which had its style before.
  Remove(*first);
  EXPECT_EQ(ColorOf(document.StyleOf(*table)), Rgb(0, 128, 0));
  insert(*first, table.Get());
  EXPECT_EQ(ColorOf(document.StyleOf(*table)), Rgb(255, 0, 0));
  // Its own style alone is renewed, after that of the second body.
  table->SetAttributeWithoutValidation(u"style", u"width: 1px");
  EXPECT_EQ(ColorOf(document.StyleOf(*table)), Rgb(0, 128, 0));

  Remove(*first);
  Remove(*second);
  EXPECT_EQ(ColorOf(document.StyleOf(*table)), Rgb(0, 0, 0));
}

// That order holds whichever style is asked for first. What is in `display:
// none` gets its style only when it is asked for, after all others.
TEST(StyleEngineTest, TablesOfQuirksModeInAnyOrder) {
  for (const std::u16string_view asked :
       {u"root", u"first", u"second", u"in", u"hidden"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(asked));
    const StyledDocument document(
        u"<html id=root><body id=first style='color: red'><table id=in></table>"
        u"<div style='display: none'><table id=hidden></table></div>");
    const cppgc::Persistent<Element> second(document->CreateElement(
        html_names::kXhtmlNamespace, std::nullopt, u"body"));
    second->SetAttributeWithoutValidation(u"id", u"second");
    second->SetAttributeWithoutValidation(u"style", u"color: green");
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    document->DocumentElement()->InsertBefore(second.Get(), nullptr,
                                              exception_state);
    ASSERT_FALSE(exception_state.HadException());

    document.StyleOf(asked);
    EXPECT_EQ(ColorOf(document.StyleOf(u"in")), Rgb(255, 0, 0));
    EXPECT_EQ(ColorOf(document.StyleOf(u"hidden")), Rgb(0, 128, 0));
  }
}

// What a document has before any rule.

TEST(StyleEngineTest, ScaledDisplay) {
  const StyledDocument document(
      u"<div id=target style='border: 1px solid; width: 100px; outline: solid;"
      u"font-size: 20px'></div>",
      {.scale = 1.25});
  const ComputedStyle& style = document.StyleOf(u"target");
  EXPECT_EQ(style.EffectiveZoom(), 1.25f);
  EXPECT_EQ(style.Width().Pixels(), 125);
  EXPECT_EQ(style.GetFontDescription().specified_size, 20);
  EXPECT_EQ(FontSize(style), 25);
  // Lines are whole pixels of the display.
  EXPECT_EQ(style.BorderTopWidth(), 1);
  EXPECT_EQ(style.OutlineWidth(), 3);
}

// Nothing sets the width, which is `medium` in the zoom of the parent.
TEST(StyleEngineTest, InitialLineWidthsInZoom) {
  const StyledDocument document(
      u"<div style='zoom: 2'><p id=in style='border: solid'></p>"
      u"<p id=out style='border: solid; zoom: 0.5'></p></div>");
  EXPECT_EQ(document.StyleOf(u"in").BorderTopWidth(), 6);
  EXPECT_EQ(document.StyleOf(u"in").OutlineWidth(), 6);
  EXPECT_EQ(document.StyleOf(u"out").OutlineWidth(), 3);
}

TEST(StyleEngineTest, DesignMode) {
  const StyledDocument document(
      u"<div id=target><p id=p contenteditable=false></p></div>");
  EXPECT_EQ(document.StyleOf(u"target").UserModify(), EUserModify::kReadOnly);

  document->SetDesignMode(u"on");
  EXPECT_EQ(document.StyleOf(u"target").UserModify(), EUserModify::kReadWrite);
}

TEST(StyleEngineTest, UserModifyInSlots) {
  const StyledDocument document(
      u"<div contenteditable><div id=host><template shadowrootmode=open>"
      u"<i id=inner></i><slot></slot></template><p id=slotted></p>"
      u"<p id=not contenteditable=false></p></div>"
      u"<details><summary id=summary></summary><p id=content></p></details>"
      u"</div>");
  EXPECT_EQ(document.StyleOf(document.ById(u"host", u"inner")).UserModify(),
            EUserModify::kReadOnly);
  EXPECT_EQ(document.StyleOf(u"not").UserModify(), EUserModify::kReadOnly);
  for (const std::u16string_view id : {u"slotted", u"summary", u"content"}) {
    EXPECT_EQ(document.StyleOf(id).UserModify(), EUserModify::kReadWrite);
  }
}

TEST(StyleEngineTest, ContentLanguage) {
  const StyledDocument document(u"<div id=target></div>");
  EXPECT_FALSE(
      document.StyleOf(u"target").GetFontDescription().locale.has_value());
  document->SetContentLanguage(u"ja");
  EXPECT_TRUE(document.StyleOf(u"target").GetFontDescription().locale ==
              std::optional<std::u16string>(u"ja"));
}

TEST(StyleEngineTest, InitialColorChange) {
  constexpr std::u16string_view kMarkup =
      u"<style>:root { color-scheme: light dark }"
      u"#initial { color: initial }</style><div id=initial></div>";
  const StyledDocument light(kMarkup);
  EXPECT_EQ(ColorOf(light.RootStyle()), Rgb(0, 0, 0));
  EXPECT_EQ(ColorOf(light.StyleOf(u"initial")), Rgb(0, 0, 0));
  EXPECT_FALSE(light.RootStyle().DarkColorScheme());

  const StyledDocument dark(kMarkup, {.prefers_dark = true});
  EXPECT_EQ(ColorOf(dark.RootStyle()), Rgb(255, 255, 255));
  EXPECT_EQ(ColorOf(dark.StyleOf(u"initial")), Rgb(255, 255, 255));
  EXPECT_TRUE(dark.RootStyle().DarkColorScheme());
}

TEST(StyleEngineTest, ColorSchemeMeta) {
  const StyledDocument document(
      u"<meta id=invalid name=color-scheme content=','>"
      u"<meta id=meta name=Color-Scheme content=' light dark '>"
      u"<meta name=color-scheme content=light><div id=target></div>",
      {.prefers_dark = true});
  EXPECT_TRUE(document.StyleOf(u"target").DarkColorScheme());

  // The first that says something counts.
  Element& meta = document.ById(u"meta");
  meta.SetAttributeWithoutValidation(u"content", u"light");
  EXPECT_FALSE(document.StyleOf(u"target").DarkColorScheme());
  document.ById(u"invalid").SetAttributeWithoutValidation(u"content", u"dark");
  EXPECT_TRUE(document.StyleOf(u"target").DarkColorScheme());

  const StyledDocument only_dark(
      u"<meta name=color-scheme content=dark><div id=target></div>");
  EXPECT_TRUE(only_dark.StyleOf(u"target").DarkColorScheme());
  const StyledDocument none(u"<div id=target></div>", {.prefers_dark = true});
  EXPECT_FALSE(none.StyleOf(u"target").DarkColorScheme());
}

TEST(StyleEngineTest, ChangedPreferredColorScheme) {
  const StyledDocument document(
      u"<style>:root { color-scheme: light dark }"
      u"@media (prefers-color-scheme: dark) { #target { width: 7px } }</style>"
      u"<div id=target></div>");
  EXPECT_FALSE(document.StyleOf(u"target").DarkColorScheme());
  for (const bool prefers_dark : {true, false}) {
    document.Engine().SetPrefersDark(prefers_dark);
    const ComputedStyle& style = document.StyleOf(u"target");
    EXPECT_EQ(style.DarkColorScheme(), prefers_dark);
    const std::string_view width = prefers_dark ? "width: 7px" : "width: auto";
    EXPECT_EQ(ValuesOf(style, width), width);
  }
}

// StyleEngine::ResolveColorSchemeForEmbedding().
TEST(StyleEngineTest, ColorSchemeOfFrames) {
  for (const bool prefers_dark : {false, true}) {
    const StyledDocument document(
        u"<iframe id=normal></iframe>"
        u"<iframe id=light style='color-scheme: light'></iframe>"
        u"<iframe id=dark style='color-scheme: dark'></iframe>"
        u"<iframe id=none style='color-scheme: light dark; display: none'>"
        u"</iframe>"
        u"<div style='display: none'><iframe id=hidden></iframe></div>",
        {.prefers_dark = prefers_dark});
    const auto prefers_dark_in = [&document](std::u16string_view id) {
      document.StyleOf(id);
      return static_cast<const HTMLFrameOwnerElement&>(document.ById(id))
          .PrefersDark();
    };
    EXPECT_FALSE(
        static_cast<const HTMLFrameOwnerElement&>(document.ById(u"dark"))
            .PrefersDark());
    EXPECT_EQ(prefers_dark_in(u"normal"), prefers_dark);
    EXPECT_FALSE(prefers_dark_in(u"light"));
    EXPECT_TRUE(prefers_dark_in(u"dark"));
    EXPECT_EQ(prefers_dark_in(u"none"), prefers_dark);
    EXPECT_FALSE(prefers_dark_in(u"hidden"));

    document.Engine().SetPrefersDark(!prefers_dark);
    EXPECT_EQ(prefers_dark_in(u"normal"), !prefers_dark);
    EXPECT_FALSE(prefers_dark_in(u"light"));
  }
}

// LocalFrame::SetZoomFactors() and Document::LayoutViewportWasResized(), which
// the document of a frame goes through.
TEST(StyleEngineTest, ChangedZoomAndViewport) {
  const StyledDocument document(
      u"<style>@media (resolution: 2dppx) { #target { min-height: 3px } }"
      u"@media (width: 100px) { #target { min-height: 4px } }</style>"
      u"<div id=target style='width: 50vw; height: 10px'></div>");
  const auto expect_sizes = [&document](float width, float height,
                                        std::optional<float> min_height) {
    const ComputedStyle& style = document.StyleOf(u"target");
    EXPECT_EQ(style.Width().Pixels(), width);
    EXPECT_EQ(style.Height().Pixels(), height);
    EXPECT_EQ(style.MinHeight().IsFixed(), min_height.has_value());
    if (min_height && style.MinHeight().IsFixed()) {
      EXPECT_EQ(style.MinHeight().Pixels(), *min_height);
    }
  };
  expect_sizes(400, 10, std::nullopt);
  document.Engine().SetInitialZoom(2);
  expect_sizes(800, 20, 6);
  EXPECT_EQ(document.RootStyle().EffectiveZoom(), 2);
  document.Engine().SetViewportSize(gfx::SizeF(100, 50));
  expect_sizes(100, 20, 8);
  document.Engine().SetInitialZoom(1);
  expect_sizes(50, 10, 4);
  document.Engine().SetViewportSize(gfx::SizeF());
  expect_sizes(0, 10, std::nullopt);
}

// LayoutEmbeddedContent::PropagateZoomFactor().
TEST(StyleEngineTest, ZoomOfFrames) {
  const StyledDocument document(
      u"<iframe id=plain></iframe>"
      u"<iframe id=zoomed style='zoom: 2'></iframe>"
      u"<div style='zoom: 1.5'><iframe id=inside></iframe></div>"
      u"<iframe id=none style='zoom: 3; display: none'></iframe>",
      {.scale = 1.25});
  const auto zoom_in = [&document](std::u16string_view id) {
    document.StyleOf(id);
    return static_cast<const HTMLFrameOwnerElement&>(document.ById(id))
        .FrameZoom();
  };
  EXPECT_EQ(zoom_in(u"plain"), 1.25f);
  EXPECT_EQ(zoom_in(u"zoomed"), 2.5f);
  EXPECT_EQ(zoom_in(u"inside"), 1.875f);
  EXPECT_EQ(zoom_in(u"none"), 1);
  // It stays while there is no box.
  Element& zoomed = document.ById(u"zoomed");
  zoomed.SetAttributeWithoutValidation(u"style", u"zoom: 3; display: none");
  EXPECT_EQ(zoom_in(u"zoomed"), 2.5f);
  zoomed.SetAttributeWithoutValidation(u"style", u"zoom: 3");
  EXPECT_EQ(zoom_in(u"zoomed"), 3.75f);
}

// Values that ask for the root, the parent or the element's place.

TEST(StyleEngineTest, RelativeUnits) {
  const StyledDocument document(
      u"<html style='font-size: 30px; line-height: 50px; width: 2em;"
      u"height: 2rlh'><div style='font-size: 10px; line-height: 2'>"
      u"<div id=target style='width: 2em; height: 2rem; min-width: 2lh;"
      u"min-height: 2rlh; max-width: 50vw; max-height: 50vh'></div></div>");
  const ComputedStyle& root = document.RootStyle();
  EXPECT_EQ(root.Width().Pixels(), 60);
  EXPECT_EQ(root.Height().Pixels(), 100);
  const ComputedStyle& style = document.StyleOf(u"target");
  EXPECT_EQ(style.Width().Pixels(), 20);
  EXPECT_EQ(style.Height().Pixels(), 60);
  EXPECT_EQ(style.MinWidth().Pixels(), 40);
  EXPECT_EQ(style.MinHeight().Pixels(), 100);
  EXPECT_EQ(style.MaxWidth().Pixels(), 400);
  EXPECT_EQ(style.MaxHeight().Pixels(), 300);
}

// What media queries take for the units of a font, whatever the root element
// has.
TEST(StyleEngineTest, SizesOfInitialFont) {
  constexpr std::u16string_view kTarget =
      u"<div id=target style='font: initial; width: 1ex; height: 1ch; "
      u"min-width: 1ic; min-height: 1cap; max-width: 1lh'></div>";
  for (const double scale : {1.0, 1.5}) {
    SCOPED_TRACE(base::NumberToString(scale));
    const StyledDocument document(
        base::StrCat(
            {kDoctype, u"<html style='font: 40px/3 monospace'>", kTarget}),
        {.scale = scale});
    // Before any element has a style, as the rules of a sheet ask for it.
    StyleEngine& engine = document.Engine();
    const double ex = engine.SizeOfInitialFont(CssUnit::kExs);
    EXPECT_EQ(engine.SizeOfInitialFont(CssUnit::kRexs), ex);

    const ComputedStyle& style = document.StyleOf(u"target");
    const auto is_size_of = [&](CssUnit unit, float pixels) {
      const double size = engine.SizeOfInitialFont(unit) * scale;
      return size > 0 && std::abs(size - pixels) < 0.001;
    };
    EXPECT_TRUE(is_size_of(CssUnit::kExs, style.Width().Pixels()));
    EXPECT_TRUE(is_size_of(CssUnit::kChs, style.Height().Pixels()));
    EXPECT_TRUE(is_size_of(CssUnit::kIcs, style.MinWidth().Pixels()));
    EXPECT_TRUE(is_size_of(CssUnit::kCaps, style.MinHeight().Pixels()));
    EXPECT_TRUE(is_size_of(CssUnit::kLhs, style.MaxWidth().Pixels()));
  }
}

TEST(StyleEngineTest, ViewportUnitsWithoutScrollbars) {
  constexpr std::u16string_view kTarget =
      u"<div id=target style='width: 100vw; height: 100vh'></div>";
  const auto size_of = [](const StyledDocument& document) {
    const ComputedStyle& style = document.StyleOf(u"target");
    return std::pair(style.Width().Pixels(), style.Height().Pixels());
  };
  // Only scrollbars that are there whatever the content is count.
  EXPECT_EQ(size_of(StyledDocument(kTarget)), std::pair(800.f, 600.f));
  EXPECT_EQ(size_of(StyledDocument(
                base::StrCat({u"<html style='overflow: auto'>", kTarget}))),
            std::pair(800.f, 600.f));
  EXPECT_EQ(size_of(StyledDocument(
                base::StrCat({u"<html style='overflow-y: scroll'>", kTarget}))),
            std::pair(785.f, 600.f));
  EXPECT_EQ(size_of(StyledDocument(base::StrCat(
                {u"<html style='overflow: scroll; scrollbar-width: thin'>",
                 kTarget}))),
            std::pair(790.f, 590.f));
}

TEST(StyleEngineTest, SiblingFunctions) {
  const StyledDocument document(
      u"<p></p>text<p id=target style='width: calc(1px * sibling-index());"
      u"height: calc(1px * sibling-count())'></p><p></p><p></p>");
  EXPECT_EQ(document.StyleOf(u"target").Width().Pixels(), 2);
  EXPECT_EQ(document.StyleOf(u"target").Height().Pixels(), 4);
}

// The tree of a rule holds only for math that is the value, or in a list of it.
TEST(StyleEngineTest, SiblingFunctionsWithoutATree) {
  const StyledDocument document(
      u"<style>@function --twice(--x <number>) returns <number> {"
      u"result: calc(var(--x) * 2) } #host::part(x) { --n: 1;"
      u"z-index: sibling-index(); order: --twice(sibling-index());"
      u"transition-duration: 1s, calc(1s * sibling-index());"
      u"transform: translateX(calc(1px * sibling-index()));"
      u"color: rgb(calc(sibling-index() * 1) 0 0) }</style><div id=host>"
      u"<template shadowrootmode=open><i></i><i></i><i id=target part=x></i>"
      u"</template></div>");
  constexpr std::string_view kValues =
      "z-index: 1; order: 6; transition-duration: 1s, 1s; "
      "transform: matrix(1, 0, 0, 1, 3, 0); color: rgb(3, 0, 0)";
  EXPECT_EQ(
      ValuesOf(document.StyleOf(document.ById(u"host", u"target")), kValues),
      kValues);
}

TEST(StyleEngineTest, SiblingFunctionsOfOtherTrees) {
  const StyledDocument document(
      u"<style>#host::part(x) { z-index: sibling-index(); "
      u"order: sibling-count() }</style><p></p><div id=host>"
      u"<template shadowrootmode=open><style>:host { z-index: sibling-index(); "
      u"order: sibling-count() } #own { order: sibling-count() }</style>"
      u"<i></i><i id=target part=x></i><i id=own></i></template></div><p></p>");
  EXPECT_EQ(ValuesOf(document.StyleOf(u"host"), "z-index: 2; order: 3"),
            "z-index: 2; order: 3");
  EXPECT_EQ(ValuesOf(document.StyleOf(document.ById(u"host", u"target")),
                     "z-index: 1; order: 1"),
            "z-index: 1; order: 1");
  EXPECT_EQ(
      ValuesOf(document.StyleOf(document.ById(u"host", u"own")), "order: 4"),
      "order: 4");
}

// The children of these are in a slot of the user agent's, which has no style
// but `display: contents` and what it inherits.
TEST(StyleEngineTest, SlotsOfTheUserAgent) {
  const StyledDocument document(
      u"<style>.host { display: grid; margin: 3px; color: red } .in { display: "
      u"inherit; margin: inherit; color: inherit }</style>"
      u"<select class=host><option id=menu class=in></select>"
      u"<select class=host multiple><option id=list class=in></select>"
      u"<select><optgroup class=host><option id=group class=in></select>"
      u"<details class=host><summary id=summary class=in></summary></details>"
      u"<object class=host><p id=object class=in></p></object>"
      u"<div class=host><p id=div class=in></p></div>");
  constexpr std::string_view kOfSlot =
      "display: contents; margin-top: 0px; color: rgb(255, 0, 0)";
  for (const std::u16string_view id :
       {u"menu", u"list", u"group", u"summary", u"object"}) {
    SCOPED_TRACE(base::UTF16ToUTF8(id));
    EXPECT_EQ(ValuesOf(document.StyleOf(id), kOfSlot), kOfSlot);
  }
  constexpr std::string_view kOfHost =
      "display: grid; margin-top: 3px; color: rgb(255, 0, 0)";
  EXPECT_EQ(ValuesOf(document.StyleOf(u"div"), kOfHost), kOfHost);
}

TEST(StyleEngineTest, RandomValues) {
  const StyledDocument document(
      u"<style>p { width: random(--key element-scoped, 0px, 1000000px);"
      u"height: random(--key, 0px, 1000000px) }</style>"
      u"<p id=first></p><p id=second></p>");
  const float first = document.StyleOf(u"first").Width().Pixels();
  const float shared = document.StyleOf(u"first").Height().Pixels();
  EXPECT_NE(first, document.StyleOf(u"second").Width().Pixels());
  EXPECT_NE(shared, 0);
  EXPECT_EQ(shared, document.StyleOf(u"second").Height().Pixels());

  document.ById(u"first").SetAttributeWithoutValidation(u"title", u"new");
  EXPECT_EQ(first, document.StyleOf(u"first").Width().Pixels());
  EXPECT_EQ(shared, document.StyleOf(u"first").Height().Pixels());
}

TEST(StyleEngineTest, FlatTreeInheritance) {
  const StyledDocument document(
      u"<div id=host style='color: red'><template shadowrootmode=open>"
      u"<div id=inner style='color: green'><slot id=slot>"
      u"<b id=fallback></b></slot></div></template>"
      u"<span id=slotted></span></div>");
  EXPECT_EQ(ColorOf(document.StyleOf(u"slotted")), Rgb(0, 128, 0));
  // The slot takes the span instead of what is in it.
  Element& fallback = document.ById(u"host", u"fallback");
  EXPECT_EQ(document.Engine().EnsureComputedStyle(fallback), nullptr);
  EXPECT_EQ(document.StyleOf(document.ById(u"host", u"slot")).Display(),
            EDisplay::kContents);

  document.ById(u"slotted").SetAttributeWithoutValidation(u"slot", u"other");
  EXPECT_EQ(document.Engine().EnsureComputedStyle(document.ById(u"slotted")),
            nullptr);
  EXPECT_EQ(ColorOf(document.StyleOf(fallback)), Rgb(0, 128, 0));
}

TEST(StyleEngineTest, GetComputedStyleOutsideFlatTreeCrash) {
  const StyledDocument document(
      u"<style>body, div { display: contents }</style>"
      u"<div id=host><template shadowrootmode=open></template>"
      u"<div id=inside></div></div><div id=non-slotted></div>");
  document.Engine().UpdateStyles();
  EXPECT_EQ(document.ById(u"inside").GetComputedStyle(), nullptr);
  document.ById(u"non-slotted")
      .SetAttributeWithoutValidation(u"style", u"color: blue");
  document.Engine().UpdateStyles();
  EXPECT_EQ(ColorOf(*document.ById(u"non-slotted").GetComputedStyle()),
            Rgb(0, 0, 255));
}

TEST(StyleEngineTest, ChildHiddenByUserAgent) {
  const StyledDocument document(
      u"<progress><b id=b></b></progress><input id=c type=checkbox><i id=i>");
  // A checkbox gets a shadow tree at its first child.
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  document.ById(u"c").AppendChild(&document.ById(u"i"), exception_state);
  document.Engine().UpdateStyles();
  for (const std::u16string_view id : {u"b", u"i"}) {
    EXPECT_FALSE(document.ById(id).GetComputedStyleOrEnsured());
    EXPECT_FALSE(document.Engine().EnsureComputedStyle(document.ById(id)));
  }
}

// Elements without a box.

TEST(StyleEngineTest, EnsuredComputedStyleRecalc) {
  const StyledDocument document(
      u"<body id=body><div id=none style='display: none'><div id=computed>"
      u"<span id=span></span></div></div>");
  Element& none = document.ById(u"none");
  Element& computed = document.ById(u"computed");
  Element& span = document.ById(u"span");
  document.Engine().UpdateStyles();
  EXPECT_TRUE(document.ById(u"body").GetComputedStyle());
  EXPECT_FALSE(none.GetComputedStyle());
  EXPECT_FALSE(computed.GetComputedStyleOrEnsured());

  const ComputedStyle& style = document.StyleOf(computed);
  EXPECT_EQ(style.Display(), EDisplay::kBlock);
  EXPECT_TRUE(style.IsEnsuredInDisplayNone());
  EXPECT_FALSE(computed.GetComputedStyle());
  EXPECT_TRUE(computed.GetComputedStyleOrEnsured());
  EXPECT_FALSE(span.GetComputedStyleOrEnsured());

  document.ById(u"body").SetAttributeWithoutValidation(u"style",
                                                       u"color: pink");
  document.Engine().UpdateStyles();
  EXPECT_FALSE(computed.GetComputedStyleOrEnsured());
  EXPECT_EQ(ColorOf(document.StyleOf(span)), Rgb(255, 192, 203));

  none.RemoveAttribute(u"style");
  document.Engine().UpdateStyles();
  EXPECT_TRUE(computed.GetComputedStyle());
  EXPECT_TRUE(span.GetComputedStyle());
}

TEST(StyleEngineTest, AreaWithoutBox) {
  const StyledDocument document(u"<map><area id=area></map>");
  document.Engine().UpdateStyles();
  const ComputedStyle* const style = document.ById(u"area").GetComputedStyle();
  ASSERT_TRUE(style);
  EXPECT_EQ(style->Display(), EDisplay::kNone);
}

// What brings a style up to date.

TEST(StyleEngineTest, StyleLastsUntilChange) {
  const StyledDocument document(u"<div id=a></div><div id=b></div>");
  const scoped_refptr<const ComputedStyle> before = &document.StyleOf(u"a");
  const uint64_t version = document.Engine().Version();
  EXPECT_EQ(&document.StyleOf(u"a"), before.get());
  EXPECT_EQ(document.Engine().Version(), version);

  // No rule asks for the class, but the language may be anyone's.
  document.ById(u"b").SetAttributeWithoutValidation(u"class", u"c");
  EXPECT_EQ(&document.StyleOf(u"a"), before.get());
  EXPECT_EQ(document.Engine().Version(), version);

  document.ById(u"b").SetAttributeWithoutValidation(u"lang", u"de");
  EXPECT_NE(&document.StyleOf(u"a"), before.get());
  EXPECT_NE(document.Engine().Version(), version);
}

TEST(StyleEngineTest, ParentThatFinishesParsing) {
  const StyledDocument document(
      u"<style>b:last-child { color: green }</style><div id=d><b "
      u"id=b></b></div>");
  Element& parent = document.ById(u"d");
  parent.BeginParsingChildren();
  EXPECT_EQ(ColorOf(document.StyleOf(u"b")), Rgb(0, 0, 0));

  parent.FinishParsingChildren();
  EXPECT_EQ(ColorOf(document.StyleOf(u"b")), Rgb(0, 128, 0));
}

TEST(StyleEngineTest, EmptyPseudo) {
  const StyledDocument document(
      u"<style>.empty:empty + span { color: green }</style>"
      u"<div id=t1 class=empty>Text</div><span id=s1></span>"
      u"<div id=t2 class=empty><b id=b></b></div><span id=s2></span>");
  EXPECT_EQ(ColorOf(document.StyleOf(u"s1")), Rgb(0, 0, 0));
  EXPECT_EQ(ColorOf(document.StyleOf(u"s2")), Rgb(0, 0, 0));

  document.ById(u"t1").SetTextContent(u"");
  Remove(document.ById(u"b"));
  EXPECT_EQ(ColorOf(document.StyleOf(u"s1")), Rgb(0, 128, 0));
  EXPECT_EQ(ColorOf(document.StyleOf(u"s2")), Rgb(0, 128, 0));

  document.ById(u"t1").SetTextContent(u"Text");
  EXPECT_EQ(ColorOf(document.StyleOf(u"s1")), Rgb(0, 0, 0));
}

TEST(StyleEngineTest, EmptiedText) {
  const StyledDocument document(
      u"<style>:empty { color: green }</style><div id=target>Text</div>");
  EXPECT_EQ(ColorOf(document.StyleOf(u"target")), Rgb(0, 0, 0));

  auto& text =
      static_cast<CharacterData&>(*document.ById(u"target").FirstChild());
  text.SetData(u"");
  EXPECT_EQ(ColorOf(document.StyleOf(u"target")), Rgb(0, 128, 0));
  text.SetData(u"Text");
  EXPECT_EQ(ColorOf(document.StyleOf(u"target")), Rgb(0, 0, 0));
}

TEST(StyleEngineTest, CustomValidity) {
  const StyledDocument document(
      u"<style>:invalid { width: 1px }</style><input id=input>");
  auto& input = static_cast<HTMLInputElement&>(document.ById(u"input"));
  EXPECT_TRUE(document.StyleOf(input).Width().IsAuto());

  input.SetCustomValidity(u"No");
  EXPECT_EQ(document.StyleOf(input).Width().Pixels(), 1);
  input.SetCustomValidity(u"");
  EXPECT_TRUE(document.StyleOf(input).Width().IsAuto());
}

TEST(StyleEngineTest, RemovedElement) {
  const StyledDocument document(u"<div id=target></div>");
  Element& target = document.ById(u"target");
  EXPECT_TRUE(document.StyleOf(target).Width().IsAuto());
  EXPECT_TRUE(target.GetComputedStyle());

  // Also before the next update.
  Remove(target);
  EXPECT_FALSE(target.GetComputedStyle());
  EXPECT_FALSE(target.GetComputedStyleOrEnsured());
  EXPECT_FALSE(target.EnsureComputedStyle());
}

// As Blink's with InActiveDocument(): no window shows this document, so its
// elements give no style, also one that was read before.
TEST(StyleEngineTest, DocumentThatNoWindowShows) {
  const StyledDocument document(u"<div id=target></div>");
  Element& target = document.ById(u"target");
  EXPECT_TRUE(document.StyleOf(target).Width().IsAuto());
  EXPECT_FALSE(target.EnsureComputedStyle());
}

TEST(StyleEngineTest, SystemColorsOfWindows) {
  constexpr std::u16string_view kHtml =
      u"<div id=target style='color: Highlight'></div>";
  const auto highlight = [&](const StyledDocumentOptions& options) {
    return ColorOf(StyledDocument(kHtml, options).StyleOf(u"target"));
  };
  EXPECT_EQ(highlight({.platform_version = "19.0.0"}), Rgb(0, 120, 212));
  EXPECT_EQ(highlight({.platform_version = "10.0.0"}), Rgb(0, 120, 215));
  EXPECT_EQ(highlight({.contrast_theme = "high-contrast-1",
                       .platform_version = "10.0.0"}),
            Rgb(0, 128, 0));
}

TEST(StyleEngineTest, StatesOfElements) {
  const StyledDocument document(
      u"<style>:checked { width: 1px } :indeterminate { height: 1px }</style>"
      u"<input id=box type=checkbox>");
  auto& box = static_cast<HTMLInputElement&>(document.ById(u"box"));
  EXPECT_TRUE(document.StyleOf(box).Width().IsAuto());

  box.SetChecked(true);
  EXPECT_EQ(document.StyleOf(box).Width().Pixels(), 1);
  EXPECT_TRUE(document.StyleOf(box).Height().IsAuto());
  box.SetIndeterminate(true);
  EXPECT_EQ(document.StyleOf(box).Height().Pixels(), 1);
}

TEST(StyleEngineTest, SheetsOfShadowTrees) {
  const StyledDocument document(
      u"<div id=host><template shadowrootmode=open>"
      u"<style id=sheet>p { color: red }</style><p id=p></p>"
      u"</template></div><p id=outside></p>");
  Element& p = document.ById(u"host", u"p");
  EXPECT_EQ(ColorOf(document.StyleOf(p)), Rgb(255, 0, 0));
  EXPECT_EQ(ColorOf(document.StyleOf(u"outside")), Rgb(0, 0, 0));

  document.ById(u"host", u"sheet").SetTextContent(u"p { color: green }");
  EXPECT_EQ(ColorOf(document.StyleOf(p)), Rgb(0, 128, 0));
}

TEST(StyleEngineTest, PropertyRules) {
  const StyledDocument document(
      u"<style id=sheet>@property --x { syntax: '<length>'; inherits: false;"
      u" initial-value: 1px }</style><style id=other></style>"
      u"<div id=host><template shadowrootmode=open><style>"
      u"@property --y { syntax: '*'; inherits: true; initial-value: a }"
      u"</style></template></div><p id=p>");
  EXPECT_EQ(TokensOf(document.StyleOf(u"p"), u"--x"), "1px");
  // Chrome registers nothing for the rules of a shadow tree.
  EXPECT_EQ(TokensOf(document.StyleOf(u"p"), u"--y"), "none");

  // Another sheet leaves what they register alone.
  const scoped_refptr<const StyleInitialData> initial_data =
      document.StyleOf(u"p").InitialData();
  document.ById(u"other").SetTextContent(u"p { --x: 1in }");
  EXPECT_EQ(TokensOf(document.StyleOf(u"p"), u"--x"), "96px");
  EXPECT_TRUE(document.StyleOf(u"p").InitialData() == initial_data);

  document.ById(u"sheet").SetTextContent(u"");
  EXPECT_EQ(TokensOf(document.StyleOf(u"p"), u"--x"), "1in");
  EXPECT_FALSE(document.StyleOf(u"p").InitialData());
}

TEST(StyleEngineTest, PropertyRuleThatCounts) {
  const auto value_of = [](std::u16string_view rules) {
    const StyledDocument document(
        base::StrCat({u"<style>", rules, u"</style><p id=p>"}));
    return TokensOf(document.StyleOf(u"p"), u"--x");
  };
  const std::u16string one =
      u"@property --x { syntax: '*'; inherits: false; initial-value: 1 }";
  const std::u16string two =
      u"@property --x { syntax: '*'; inherits: false; initial-value: 2 }";
  EXPECT_EQ(value_of(base::StrCat({one, two})), "2");
  EXPECT_EQ(value_of(base::StrCat({one, u"@layer a {", two, u"}"})), "1");
  EXPECT_EQ(value_of(base::StrCat(
                {u"@layer a, b; @layer b {", one, u"} @layer a {", two, u"}"})),
            "1");
}

TEST(StyleEngineTest, RegisteredProperties) {
  const StyledDocument document(u"<p id=p style='--x: 1in'></p>");
  const StyledDocument other(u"<p id=p style='--x: 1in'></p>");
  EXPECT_EQ(TokensOf(document.StyleOf(u"p"), u"--x"), "1in");
  EXPECT_EQ(TokensOf(other.StyleOf(u"p"), u"--x"), "1in");
  const uint64_t version = document.Engine().UpdateVersion();
  const uint64_t other_version = other.Engine().UpdateVersion();

  for (const std::u16string_view name : {u"--x", u"--y", u"--z"}) {
    document->EnsurePropertyRegistry().RegisterProperty(
        name, base::MakeRefCounted<PropertyRegistration>(
                  *CssSyntaxDefinition::FromString(
                      u"<length>", bindings::RuntimeFeatureSet::Stable()),
                  /*inherits=*/false,
                  CssNumericLiteralValue::Create(2, CssUnit::kPixels)));
    style_invalidation::DidChangeDocument(*document);
  }
  EXPECT_EQ(TokensOf(document.StyleOf(u"p"), u"--x"), "96px");
  EXPECT_EQ(TokensOf(document.StyleOf(u"p"), u"--z"), "2px");
  EXPECT_NE(document.Engine().UpdateVersion(), version);
  // Its styles stay as they are.
  EXPECT_EQ(other.Engine().UpdateVersion(), other_version);
  EXPECT_EQ(TokensOf(other.StyleOf(u"p"), u"--x"), "1in");
}

}  // namespace mitto
