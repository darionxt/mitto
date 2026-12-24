// What properties compute to, by their declarations, from the rules of Blink's
// converters, which have few tests of their own.

#include "mitto/style/style_builder_converter.h"

#include <stddef.h>
#include <stdint.h>

#include <cmath>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "mitto/css/css_text_values.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/list_style_type_data.h"
#include "mitto/style/style_font.h"
#include "mitto/test/style/test_cascade.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Description = StyleFontDescription;

Description TestFont(std::string_view declarations) {
  return TestStyle(declarations)->GetFontDescription();
}

// What an element has in a parent with other declarations.
scoped_refptr<const ComputedStyle> TestChildStyle(
    std::string_view parent_declarations,
    std::string_view declarations) {
  TestCascade cascade({.parent_style = TestStyle(parent_declarations).get()});
  cascade.Add(declarations);
  cascade.Apply();
  return cascade.Style();
}

}  // namespace

TEST(StyleBuilderConverterTest, BorderWidths) {
  static constexpr struct {
    const char* width;
    int expected;
    int expected_at_zoom;
  } kCases[] = {
      {"thin", 1, 1},   {"medium", 3, 4},  {"thick", 5, 7}, {"0", 0, 0},
      {"0.1px", 1, 1},  {"1px", 1, 1},     {"1.9px", 1, 2}, {"2px", 2, 3},
      {"0.5em", 8, 12}, {"initial", 3, 4},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.width);
    for (const bool is_zoomed : {false, true}) {
      const scoped_refptr<const ComputedStyle> style = TestStyle(base::StrCat(
          {is_zoomed ? "zoom:1.5;" : "", "border-top-width:", test.width,
           ";outline-width:", test.width}));
      const int expected = is_zoomed ? test.expected_at_zoom : test.expected;
      EXPECT_EQ(style->SpecifiedBorderTopWidth(), expected);
      EXPECT_EQ(style->OutlineWidth(), expected);
    }
  }
}

TEST(StyleBuilderConverterTest, OutlineOffset) {
  static constexpr struct {
    const char* offset;
    int expected;
  } kCases[] = {
      {"0", 0},     {"0.2px", 1},   {"-0.2px", -1},
      {"2.9px", 2}, {"-2.9px", -2}, {"1em", 16},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.offset);
    EXPECT_EQ(TestStyle(base::StrCat({"outline-offset:", test.offset}))
                  ->OutlineOffset(),
              test.expected);
  }
}

TEST(StyleBuilderConverterTest, LineHeight) {
  static constexpr struct {
    const char* height;
    Length::Type type;
    float expected;
  } kCases[] = {
      {"1.5", Length::kPercent, 150},
      {"30px", Length::kFixed, 30},
      {"2em", Length::kFixed, 40},
      {"150%", Length::kFixed, 30},
      // What comes after the percentage's point is cut off.
      {"150.9%", Length::kFixed, 30},
      {"calc(1px + 50%)", Length::kFixed, 11},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.height);
    const Length height =
        TestStyle(base::StrCat({"font-size:20px; line-height:", test.height}))
            ->LineHeight();
    EXPECT_TRUE(height.GetType() == test.type);
    EXPECT_EQ(height.IsPercent() ? height.Percent() : height.Pixels(),
              test.expected);
  }
  EXPECT_TRUE(TestStyle("line-height:3; line-height:normal")->LineHeight() ==
              ComputedStyle::Initial().LineHeight());
}

TEST(StyleBuilderConverterTest, Sizes) {
  static constexpr struct {
    const char* size;
    Length::Type type;
  } kCases[] = {
      {"auto", Length::kAuto},
      {"min-content", Length::kMinContent},
      {"-webkit-min-content", Length::kMinContent},
      {"max-content", Length::kMaxContent},
      {"fit-content", Length::kFitContent},
      {"stretch", Length::kStretch},
      {"-webkit-fill-available", Length::kStretch},
      {"10%", Length::kPercent},
      {"10px", Length::kFixed},
      {"calc(10px + 10%)", Length::kCalculated},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.size);
    EXPECT_TRUE(
        TestStyle(base::StrCat({"width:", test.size}))->Width().GetType() ==
        test.type);
  }
  EXPECT_TRUE(TestStyle("max-width:1px; max-width:none")->MaxWidth().IsNone());
}

TEST(StyleBuilderConverterTest, FontSizes) {
  static constexpr struct {
    const char* size;
    float expected;
    bool is_absolute;
  } kCases[] = {
      {"30px", 30, true},
      {"1.5em", 15, false},
      {"150%", 15, false},
      {"calc(10% + 12px)", 13, true},
      {"smaller", 10 / 1.2f, false},
      {"larger", 12, false},
      {"large", 18, false},
      {"2rem", 40, true},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.size);
    // A parent whose size is a multiple of the root's.
    const scoped_refptr<const ComputedStyle> root = TestStyle("font-size:20px");
    ComputedStyleBuilder builder(TestInitialStyle());
    FontBuilder font_builder(builder, TestFontCache(), /*quirks_mode=*/false);
    font_builder.SetSize({.value = 10});
    font_builder.CreateFont(TestInitialStyle());
    const scoped_refptr<const ComputedStyle> parent = builder.BuildStyle();
    TestCascade cascade(
        {.parent_style = parent.get(), .root_style = root.get()});
    cascade.Add("font-size", test.size);
    cascade.Apply();
    const Description description = cascade.Style()->GetFontDescription();
    EXPECT_EQ(description.computed_size, test.expected);
    EXPECT_EQ(description.is_absolute_size, test.is_absolute);
  }
}

TEST(StyleBuilderConverterTest, SystemFonts) {
  static constexpr struct {
    const char* font;
    std::u16string_view family;
    float size;
  } kCases[] = {
      {"caption", u"Arial", 16},
      {"icon", u"Arial", 16},
      {"message-box", u"Arial", 16},
      {"menu", u"Segoe UI", 12},
      {"small-caption", u"Segoe UI", 12},
      {"status-bar", u"Segoe UI", 12},
      {"-webkit-small-control", u"Arial", 13.333333f},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.font);
    const scoped_refptr<const ComputedStyle> style = TestStyle(base::StrCat(
        {"font:italic small-caps bold 9px/5 serif; font:", test.font}));
    const Description& description = style->GetFontDescription();
    ASSERT_EQ(description.families.size(), 1u);
    EXPECT_EQ(description.families[0].name, test.family);
    EXPECT_FALSE(description.families[0].is_generic);
    EXPECT_EQ(description.computed_size, test.size);
    EXPECT_TRUE(description.is_absolute_size);
    EXPECT_EQ(description.weight.value(), 400);
    EXPECT_EQ(description.style.value(), 0);
    EXPECT_TRUE(description.variant_caps == Description::VariantCaps::kNormal);
    EXPECT_TRUE(style->LineHeight() == ComputedStyle::Initial().LineHeight());
  }
}

TEST(StyleBuilderConverterTest, FontFamilies) {
  const Description description =
      TestFont("font-family:Arial, serif, 'A B', system-ui, monospace");
  ASSERT_EQ(description.families.size(), 5u);
  size_t index = 0;
  for (const auto& [name, is_generic] :
       std::initializer_list<std::pair<std::u16string_view, bool>>{
           {u"Arial", false},
           {u"serif", true},
           {u"A B", false},
           {u"system-ui", true},
           {u"monospace", true}}) {
    EXPECT_EQ(description.families[index].name, name);
    EXPECT_EQ(description.families[index].is_generic, is_generic);
    ++index;
  }
  EXPECT_TRUE(description.generic_family ==
              Description::GenericFamily::kMonospace);
}

TEST(StyleBuilderConverterTest, FontWeights) {
  static constexpr struct {
    const char* parent;
    float bolder;
    float lighter;
  } kCases[] = {
      {"50", 400, 50},   {"100", 400, 100}, {"300", 400, 100},
      {"350", 700, 100}, {"400", 700, 100}, {"550", 900, 400},
      {"700", 900, 400}, {"750", 900, 700}, {"900", 900, 700},
      {"950", 950, 700},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.parent);
    const std::string parent = base::StrCat({"font-weight:", test.parent});
    EXPECT_EQ(TestChildStyle(parent, "font-weight:bolder")
                  ->GetFontDescription()
                  .weight.value(),
              test.bolder);
    EXPECT_EQ(TestChildStyle(parent, "font-weight:lighter")
                  ->GetFontDescription()
                  .weight.value(),
              test.lighter);
  }
  EXPECT_EQ(TestFont("font-weight:bold").weight.value(), 700);
  EXPECT_EQ(TestFont("font-weight:calc(2000)").weight.value(), 1000);
}

TEST(StyleBuilderConverterTest, FontStyles) {
  using Syntax = Description::StyleSyntax;
  static constexpr struct {
    const char* style;
    float slope;
    Syntax syntax;
  } kCases[] = {
      {"normal", 0, Syntax::kImplicitAngle},
      {"italic", 14, Syntax::kItalicKeyword},
      {"oblique", 14, Syntax::kImplicitAngle},
      {"oblique 14deg", 14, Syntax::kExplicitAngle},
      {"oblique 20deg", 20, Syntax::kExplicitAngle},
      {"oblique -0.05turn", -18, Syntax::kExplicitAngle},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.style);
    const scoped_refptr<const ComputedStyle> style =
        TestStyle(base::StrCat({"font-style:", test.style}));
    EXPECT_EQ(style->GetFontDescription().style.value(), test.slope);
    EXPECT_TRUE(style->GetFontDescription().style_syntax == test.syntax);
    TestCascade child({.parent_style = style.get()});
    child.Add("font-style:normal; font-style:inherit");
    child.Apply();
    EXPECT_TRUE(child.Style()->GetFontDescription() ==
                style->GetFontDescription());
  }
}

TEST(StyleBuilderConverterTest, InitialFontStyle) {
  using Syntax = Description::StyleSyntax;
  for (const char* parent : {"font-style:italic", "font-style:oblique 20deg"}) {
    for (const char* declarations :
         {"font-style:initial", "font:initial", "all:initial"}) {
      SCOPED_TRACE(base::StrCat({parent, "; ", declarations}));
      const Description description =
          TestChildStyle(parent, declarations)->GetFontDescription();
      EXPECT_EQ(description.style.value(), 0);
      EXPECT_TRUE(description.style_syntax == Syntax::kImplicitAngle);
    }
    for (const char* declarations :
         {"font-style:unset", "font:unset", "all:unset", "font-style:revert"}) {
      SCOPED_TRACE(base::StrCat({parent, "; ", declarations}));
      EXPECT_TRUE(TestChildStyle(parent, declarations)->GetFontDescription() ==
                  TestFont(parent));
    }
  }
}

TEST(StyleBuilderConverterTest, FontStretch) {
  EXPECT_EQ(TestFont("font-stretch:extra-condensed").stretch.value(), 62.5f);
  EXPECT_EQ(TestFont("font-stretch:110%").stretch.value(), 110);
  EXPECT_EQ(TestFont("font-stretch:ultra-expanded").stretch.value(), 200);
}

TEST(StyleBuilderConverterTest, FontVariants) {
  using State = Description::LigaturesState;
  const Description none = TestFont("font-variant-ligatures:none");
  EXPECT_TRUE(none.variant_ligatures ==
              (Description::VariantLigatures{.common = State::kDisabled,
                                             .discretionary = State::kDisabled,
                                             .historical = State::kDisabled,
                                             .contextual = State::kDisabled}));
  const Description ligatures = TestFont(
      "font-variant-ligatures:no-common-ligatures historical-ligatures");
  EXPECT_TRUE(ligatures.variant_ligatures ==
              (Description::VariantLigatures{.common = State::kDisabled,
                                             .historical = State::kEnabled}));

  using Numeric = Description::VariantNumeric;
  EXPECT_TRUE(TestFont("font-variant-numeric:oldstyle-nums tabular-nums "
                       "stacked-fractions ordinal slashed-zero")
                  .variant_numeric ==
              (Numeric{.figure = Numeric::Figure::kOldstyle,
                       .spacing = Numeric::Spacing::kTabular,
                       .fraction = Numeric::Fraction::kStacked,
                       .ordinal = true,
                       .slashed_zero = true}));

  using EastAsian = Description::VariantEastAsian;
  EXPECT_TRUE(TestFont("font-variant-east-asian:jis78 full-width ruby")
                  .variant_east_asian ==
              (EastAsian{.form = EastAsian::Form::kJis78,
                         .width = EastAsian::Width::kFull,
                         .ruby = true}));

  EXPECT_TRUE(TestFont("font-variant-caps:all-petite-caps").variant_caps ==
              Description::VariantCaps::kAllPetiteCaps);
  EXPECT_TRUE(TestFont("font-variant-position:super").variant_position ==
              Description::VariantPosition::kSuper);
  EXPECT_TRUE(TestFont("font-variant-emoji:unicode").variant_emoji ==
              Description::VariantEmoji::kUnicode);
}

TEST(StyleBuilderConverterTest, FontSettings) {
  const Description description = TestFont(
      "font-feature-settings:'smcp' on, 'liga' 0, 'smcp' 3;"
      "font-variation-settings:'wght' 1, 'opsz' 2.5, 'wght' 700");
  ASSERT_EQ(description.feature_settings.size(), 2u);
  EXPECT_EQ(description.feature_settings[0].tag, "liga");
  EXPECT_EQ(description.feature_settings[0].value, 0);
  EXPECT_EQ(description.feature_settings[1].tag, "smcp");
  EXPECT_EQ(description.feature_settings[1].value, 3);
  ASSERT_EQ(description.variation_settings.size(), 2u);
  EXPECT_EQ(description.variation_settings[0].tag, "opsz");
  EXPECT_EQ(description.variation_settings[0].value, 2.5f);
  EXPECT_EQ(description.variation_settings[1].tag, "wght");
  EXPECT_EQ(description.variation_settings[1].value, 700);
}

// Every property that sets a part of the font, whose next description starts as
// the parent's.
TEST(StyleBuilderConverterTest, InitialFonts) {
  static constexpr struct {
    const char* property;
    const char* value;
  } kCases[] = {
      {"-webkit-font-smoothing", "antialiased"},
      {"-webkit-locale", "'fr'"},
      {"font-family", "monospace"},
      {"font-feature-settings", "'smcp'"},
      {"font-kerning", "none"},
      {"font-language-override", "'SRB'"},
      {"font-optical-sizing", "none"},
      {"font-palette", "dark"},
      {"font-size", "30px"},
      {"font-size-adjust", "0.5"},
      {"font-stretch", "condensed"},
      {"font-style", "italic"},
      {"font-synthesis-small-caps", "none"},
      {"font-synthesis-style", "none"},
      {"font-synthesis-weight", "none"},
      {"font-variant-alternates", "historical-forms"},
      {"font-variant-caps", "small-caps"},
      {"font-variant-east-asian", "jis78"},
      {"font-variant-emoji", "emoji"},
      {"font-variant-ligatures", "none"},
      {"font-variant-numeric", "ordinal"},
      {"font-variant-position", "sub"},
      {"font-variation-settings", "'wght' 1"},
      {"font-weight", "bold"},
      {"letter-spacing", "1px"},
      {"text-rendering", "geometricPrecision"},
      {"text-spacing-trim", "space-all"},
      {"word-spacing", "1px"},
  };
  const Description& initial = TestInitialStyle().GetFontDescription();
  const auto expect_initial = [&initial](std::string_view parent,
                                         std::string_view declarations) {
    Description description =
        TestChildStyle(parent, declarations)->GetFontDescription();
    // The parent's stays, as in Blink, but only a font with a font-size-adjust
    // has this size.
    description.adjusted_size = initial.adjusted_size;
    EXPECT_TRUE(description == initial);
  };
  std::string every_value;
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.property);
    const std::string parent =
        base::StrCat({test.property, ":", test.value, ";"});
    EXPECT_FALSE(TestFont(parent) == initial);
    expect_initial(parent, base::StrCat({test.property, ":initial"}));
    base::StrAppend(&every_value, {parent});
  }
  expect_initial(every_value, "all:initial");
}

TEST(StyleBuilderConverterTest, Boxes) {
  const scoped_refptr<const ComputedStyle> style = TestStyle(
      "aspect-ratio:auto 16 / 9; contain-intrinsic-width:auto 30px;"
      "contain-intrinsic-height:none; overflow-clip-margin:content-box 1.51px;"
      "border-top-left-radius:10px 20%; clip:rect(1px, auto, 3px, 4px);"
      "margin-top:1em; z-index:3; order:-2");
  EXPECT_TRUE(style->AspectRatio() ==
              StyleAspectRatio(EAspectRatioType::kAutoAndRatio, {16, 9}));
  EXPECT_TRUE(style->ContainIntrinsicWidth() ==
              StyleIntrinsicLength(/*has_auto=*/true, Length::Fixed(30)));
  EXPECT_TRUE(style->ContainIntrinsicHeight().IsNoOp());
  ASSERT_TRUE(style->OverflowClipMargin().has_value());
  EXPECT_TRUE(style->OverflowClipMargin()->GetReferenceBox() ==
              StyleOverflowClipMargin::ReferenceBox::kContentBox);
  // In layout's units of 1/64.
  EXPECT_EQ(style->OverflowClipMargin()->GetMargin(), 1.5f);
  EXPECT_TRUE(style->BorderTopLeftRadius() ==
              LengthSize(Length::Fixed(10), Length::Percent(20)));
  EXPECT_TRUE(style->Clip() == LengthBox(Length::Fixed(1), Length::Auto(),
                                         Length::Fixed(3), Length::Fixed(4)));
  EXPECT_EQ(style->MarginTop().Pixels(), 16);
  EXPECT_FALSE(style->MarginTop().Quirk());
  EXPECT_EQ(style->ZIndex(), 3);
  EXPECT_EQ(style->Order(), -2);
}

TEST(StyleBuilderConverterTest, CornerShapes) {
  constexpr double kInfinity = std::numeric_limits<double>::infinity();
  static constexpr struct {
    const char* shape;
    double parameter;
  } kCases[] = {
      {"round", 1},
      {"squircle", 2},
      {"square", kInfinity},
      {"bevel", 0},
      {"scoop", -1},
      {"notch", -kInfinity},
      {"superellipse(1.7)", 1.7},
      {"superellipse(-infinity)", -kInfinity},
      {"superellipse(calc(1 + 2))", 3},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.shape);
    EXPECT_EQ(TestStyle(base::StrCat({"corner-top-left-shape:", test.shape}))
                  ->CornerTopLeftShape()
                  .Parameter(),
              test.parameter);
  }
}

TEST(StyleBuilderConverterTest, Displays) {
  static constexpr struct {
    const char* display;
    EDisplay expected;
  } kCases[] = {
      {"block", EDisplay::kBlock},
      {"block flow", EDisplay::kBlock},
      {"inline flow-root", EDisplay::kInlineBlock},
      {"flow-root", EDisplay::kFlowRoot},
      {"inline flex", EDisplay::kInlineFlex},
      {"table inline", EDisplay::kInlineTable},
      {"block ruby", EDisplay::kBlockRuby},
      {"list-item", EDisplay::kListItem},
      {"inline list-item", EDisplay::kInlineListItem},
      {"flow-root list-item", EDisplay::kFlowRootListItem},
      {"inline flow-root list-item", EDisplay::kInlineFlowRootListItem},
      {"none", EDisplay::kNone},
      {"contents", EDisplay::kContents},
      {"-webkit-inline-box", EDisplay::kWebkitInlineBox},
      {"table-cell", EDisplay::kTableCell},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.display);
    EXPECT_TRUE(
        TestStyle(base::StrCat({"display:", test.display}))->Display() ==
        test.expected);
  }
}

TEST(StyleBuilderConverterTest, Text) {
  const scoped_refptr<const ComputedStyle> style = TestStyle(
      "text-indent:2em each-line; tab-size:30px;"
      "text-decoration-thickness:from-font; text-underline-position:under left;"
      "text-emphasis-position:under left; text-emphasis-style:open;"
      "quotes:'<' '>' '[' ']'; text-overflow:ellipsis;"
      "hyphenate-limit-chars:auto 3; initial-letter:3 2;"
      "text-shadow:1px 2px 3px red, 4px 5px;"
      "-webkit-text-stroke-width:thin; hyphenate-character:'='");
  EXPECT_EQ(style->TextIndent().Pixels(), 32);
  EXPECT_TRUE(style->GetTextIndentFlags() == TextIndentFlags::kEachLine);
  EXPECT_TRUE(style->GetTabSize() == TabSize(30, TabSizeValueType::kLength));
  EXPECT_TRUE(style->GetTextDecorationThickness().IsFromFont());
  EXPECT_TRUE(style->GetTextUnderlinePosition() ==
              (TextUnderlinePosition::kUnder | TextUnderlinePosition::kLeft));
  EXPECT_TRUE(style->GetTextEmphasisPosition() ==
              TextEmphasisPosition::kUnderLeft);
  EXPECT_TRUE(style->GetTextEmphasisFill() == TextEmphasisFill::kOpen);
  // The shape that horizontal text has.
  EXPECT_TRUE(style->GetTextEmphasisMark() == TextEmphasisMark::kDot);
  ASSERT_TRUE(style->Quotes());
  EXPECT_EQ(style->Quotes()->Pairs().size(), 2u);
  EXPECT_TRUE(style->TextOverflow().GetType() ==
              TextOverflowData::Type::kEllipsis);
  EXPECT_TRUE(style->HyphenateLimitChars() ==
              StyleHyphenateLimitChars(0, 3, 0));
  EXPECT_TRUE(style->InitialLetter() == StyleInitialLetter(3, 2));
  ASSERT_TRUE(style->TextShadow());
  ASSERT_EQ(style->TextShadow()->Shadows().size(), 2u);
  EXPECT_EQ(style->TextShadow()->Shadows()[0].blur, 3);
  EXPECT_TRUE(style->TextShadow()->Shadows()[1].color.IsCurrentColor());
  EXPECT_EQ(style->TextStrokeWidth(), 16 / 48.0f);
  EXPECT_TRUE(style->HyphenationString() == u"=");
}

TEST(StyleBuilderConverterTest, KeywordsThatAreNoValue) {
  const scoped_refptr<const ComputedStyle> style = TestStyle(
      "quotes:auto; text-shadow:none; scrollbar-color:auto;"
      "list-style-type:none; hyphenate-character:auto");
  EXPECT_FALSE(style->Quotes());
  EXPECT_FALSE(style->TextShadow());
  EXPECT_FALSE(style->ScrollbarColor());
  EXPECT_FALSE(style->ListStyleType());
  EXPECT_FALSE(style->HyphenationString().has_value());
  const scoped_refptr<const ComputedStyle> none = TestStyle("quotes:none");
  ASSERT_TRUE(none->Quotes());
  EXPECT_EQ(none->Quotes()->Pairs().size(), 0u);
}

TEST(StyleBuilderConverterTest, ListStyleTypes) {
  const scoped_refptr<const ComputedStyle> name =
      TestStyle("list-style-type:lower-greek");
  ASSERT_TRUE(name->ListStyleType());
  EXPECT_TRUE(name->ListStyleType()->IsCounterStyle());
  const scoped_refptr<const ComputedStyle> string =
      TestStyle("list-style-type:'-'");
  ASSERT_TRUE(string->ListStyleType());
  EXPECT_TRUE(string->ListStyleType()->IsString());
  const scoped_refptr<const ComputedStyle> symbols =
      TestStyle("list-style-type:symbols(cyclic '*')");
  ASSERT_TRUE(symbols->ListStyleType());
  EXPECT_TRUE(symbols->ListStyleType()->IsSymbols());
}

TEST(StyleBuilderConverterTest, TextAlign) {
  static constexpr struct {
    const char* parent;
    const char* child;
    ETextAlign expected;
  } kCases[] = {
      {"text-align:start", "text-align:-webkit-match-parent",
       ETextAlign::kLeft},
      {"direction:rtl", "text-align:-webkit-match-parent", ETextAlign::kRight},
      {"text-align:end", "text-align:-webkit-match-parent", ETextAlign::kRight},
      {"text-align:center", "text-align:-webkit-match-parent",
       ETextAlign::kCenter},
      {"text-align:justify", "text-align:center", ETextAlign::kCenter},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.parent);
    const scoped_refptr<const ComputedStyle> root = TestStyle("");
    TestCascade cascade({.parent_style = TestStyle(test.parent).get(),
                         .root_style = root.get()});
    cascade.Add(test.child);
    cascade.Apply();
    EXPECT_TRUE(cascade.Style()->GetTextAlign() == test.expected);
  }
  // The root has no parent to match.
  EXPECT_TRUE(TestStyle("text-align:-webkit-match-parent")->GetTextAlign() ==
              ETextAlign::kStart);
}

TEST(StyleBuilderConverterTest, MathDepth) {
  static constexpr struct {
    const char* depth;
    int expected;
  } kCases[] = {
      {"5", 5},
      {"add(-3)", -1},
      {"auto-add", 3},
      {"add(99999999)", std::numeric_limits<int16_t>::max()},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.depth);
    EXPECT_EQ(TestChildStyle("math-depth:2; math-style:compact",
                             base::StrCat({"math-depth:", test.depth}))
                  ->MathDepth(),
              test.expected);
  }
  EXPECT_EQ(
      TestChildStyle("math-depth:2; math-style:normal", "math-depth:auto-add")
          ->MathDepth(),
      2);
}

// With a font that has no table for mathematics.
TEST(StyleBuilderConverterTest, MathFontSizes) {
  static constexpr struct {
    const char* depth;
    float expected;
  } kCases[] = {
      {"0", 100},
      {"1", 100 * 0.71f},
      {"2", 100 * 0.71f * 0.71f},
      {"-1", 100 / 0.71f},
  };
  for (const auto& test : kCases) {
    SCOPED_TRACE(test.depth);
    const float size =
        TestChildStyle("font-size:100px", base::StrCat({"font-size:math; "
                                                        "math-depth:",
                                                        test.depth}))
            ->GetFontDescription()
            .computed_size;
    EXPECT_TRUE(std::abs(size - test.expected) < 0.001);
  }
}

TEST(StyleBuilderConverterTest, Overflow) {
  const scoped_refptr<const ComputedStyle> style =
      TestStyle("overflow:visible hidden");
  EXPECT_TRUE(style->OverflowX() == EOverflow::kVisible);
  EXPECT_TRUE(style->OverflowY() == EOverflow::kHidden);
  EXPECT_TRUE(style->HasExplicitOverflowXVisible());
  EXPECT_FALSE(style->HasExplicitOverflowYVisible());
}

TEST(StyleBuilderConverterTest, OutlineStyles) {
  const scoped_refptr<const ComputedStyle> automatic =
      TestStyle("outline-style:auto");
  EXPECT_TRUE(automatic->OutlineStyleIsAuto());
  EXPECT_TRUE(automatic->OutlineStyle() == EBorderStyle::kDotted);
  const scoped_refptr<const ComputedStyle> solid =
      TestStyle("outline-style:auto; outline-style:solid");
  EXPECT_FALSE(solid->OutlineStyleIsAuto());
  EXPECT_TRUE(solid->OutlineStyle() == EBorderStyle::kSolid);
}

}  // namespace mitto
