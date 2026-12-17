// The tests of the properties of fonts. Blink tests their parsing in Web
// Platform Tests alone, so the texts here are those that Chrome for Testing 157
// gave for each declaration, with no shorthand put together.

#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/css/declaration_expectations.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

TEST(CssFontPropertiesTest, Fonts) {
  ExpectDeclarations({
      {u"font: italic small-caps bold condensed 12px/30px Georgia, serif",
       u"font-style: italic; font-variant-caps: small-caps; "
       u"font-variant-ligatures: normal; font-variant-numeric: normal; "
       u"font-variant-east-asian: normal; font-variant-alternates: normal; "
       u"font-size-adjust: none; font-language-override: normal; font-kerning: "
       u"auto; font-optical-sizing: auto; font-feature-settings: normal; "
       u"font-variation-settings: normal; font-variant-position: normal; "
       u"font-variant-emoji: normal; font-weight: bold; font-stretch: "
       u"condensed; font-size: 12px; line-height: 30px; font-family: Georgia, "
       u"serif;"},
      {u"font: 12px/1.5 'Fira Sans', sans-serif",
       u"font-style: normal; font-variant-caps: normal; "
       u"font-variant-ligatures: normal; font-variant-numeric: normal; "
       u"font-variant-east-asian: normal; font-variant-alternates: normal; "
       u"font-size-adjust: none; font-language-override: normal; font-kerning: "
       u"auto; font-optical-sizing: auto; font-feature-settings: normal; "
       u"font-variation-settings: normal; font-variant-position: normal; "
       u"font-variant-emoji: normal; font-weight: normal; font-stretch: "
       u"normal; font-size: 12px; line-height: 1.5; font-family: \"Fira "
       u"Sans\", sans-serif;"},
      {u"font: caption",
       u"font-style: ; font-variant-ligatures: ; font-variant-caps: ; "
       u"font-variant-numeric: ; font-variant-east-asian: ; "
       u"font-variant-alternates: ; font-variant-position: ; "
       u"font-variant-emoji: ; font-weight: ; font-stretch: ; font-size: ; "
       u"line-height: ; font-family: ; font-optical-sizing: ; "
       u"font-size-adjust: ; font-kerning: ; font-feature-settings: ; "
       u"font-variation-settings: ; font-language-override: ;"},
      {u"font: oblique 10deg 12px a",
       u"font-style: oblique 10deg; font-variant-caps: normal; "
       u"font-variant-ligatures: normal; font-variant-numeric: normal; "
       u"font-variant-east-asian: normal; font-variant-alternates: normal; "
       u"font-size-adjust: none; font-language-override: normal; font-kerning: "
       u"auto; font-optical-sizing: auto; font-feature-settings: normal; "
       u"font-variation-settings: normal; font-variant-position: normal; "
       u"font-variant-emoji: normal; font-weight: normal; font-stretch: "
       u"normal; font-size: 12px; line-height: normal; font-family: a;"},
  });
  ExpectRefused({u"font: 12px", u"font: serif", u"font: 12px/ serif",
                 u"font: bold bold 12px a", u"font: all-small-caps 12px a",
                 u"font: 50% 12px a", u"font: 12px a, inherit",
                 u"font: caption 12px"});
}

TEST(CssFontPropertiesTest, Families) {
  ExpectDeclarations({
      {u"font-family: serif;"},
      {u"font-family: a b", u"font-family: \"a b\";"},
      {u"font-family: 'a b'", u"font-family: \"a b\";"},
      {u"font-family: 'a', \"b c\", system-ui",
       u"font-family: a, \"b c\", system-ui;"},
      {u"font-family: -webkit-body;"},
      {u"font-family: -webkit-standard;"},
      {u"font-family: BlinkMacSystemFont;"},
      {u"font-family: inherit a", u"font-family: \"inherit a\";"},
      {u"font-family: a inherit", u"font-family: \"a inherit\";"},
      {u"font-family: 'serif'", u"font-family: \"serif\";"},
      {u"font-family: math;"},
      {u"font-family: ui-serif;"},
  });
  ExpectRefused({u"font-family: default", u"font-family: a,",
                 u"font-family: 1a", u"font-family: a, initial",
                 u"font-family: serif a"});
}

TEST(CssFontPropertiesTest, SizesAndWeights) {
  ExpectDeclarations({
      {u"font-size: 12px;"},
      {u"font-size: 0", u"font-size: 0px;"},
      {u"font-size: medium;"},
      {u"font-size: larger;"},
      {u"font-size: math;"},
      {u"font-size: -webkit-xxx-large;"},
      {u"font-size: calc(1em + 10%)", u"font-size: calc(10% + 1em);"},
      {u"font-size-adjust: none;"},
      {u"font-size-adjust: 0.5;"},
      {u"font-size-adjust: from-font;"},
      {u"font-size-adjust: ex-height 0.5", u"font-size-adjust: 0.5;"},
      {u"font-size-adjust: cap-height from-font;"},
      {u"font-weight: 400;"},
      {u"font-weight: 1;"},
      {u"font-weight: 1000;"},
      {u"font-weight: bold;"},
      {u"font-weight: lighter;"},
      {u"font-weight: calc(100 * 4)", u"font-weight: calc(400);"},
      {u"line-height: normal;"},
      {u"line-height: 1.5;"},
      {u"line-height: 150%;"},
      {u"line-height: 0;"},
  });
  ExpectRefused({u"font-size: -1px", u"font-size: 12", u"font-size: auto",
                 u"font-size-adjust: -1", u"font-size-adjust: ex-height",
                 u"font-weight: 0", u"font-weight: 1001",
                 u"font-weight: 400 700", u"line-height: -1",
                 u"line-height: auto"});
}

TEST(CssFontPropertiesTest, StylesAndStretches) {
  ExpectDeclarations({
      {u"font-style: normal;"},
      {u"font-style: italic;"},
      {u"font-style: oblique;"},
      {u"font-style: oblique 14deg;"},
      {u"font-style: oblique 10deg;"},
      {u"font-style: oblique 0deg", u"font-style: normal;"},
      {u"font-style: oblique calc(10deg + 4deg)",
       u"font-style: oblique calc(14deg);"},
      {u"font-style: oblique -90deg;"},
      {u"font-stretch: 50%;"},
      {u"font-stretch: condensed;"},
      {u"font-stretch: ultra-expanded;"},
  });
  ExpectRefused({u"font-style: oblique 91deg", u"font-style: italic 10deg",
                 u"font-style: oblique 10deg 20deg", u"font-stretch: -1%",
                 u"font-stretch: 50% 100%", u"font-stretch: 1"});
}

TEST(CssFontPropertiesTest, FeatureSettings) {
  ExpectDeclarations({
      {u"font-feature-settings: normal;"},
      {u"font-feature-settings: 'liga'", u"font-feature-settings: \"liga\";"},
      {u"font-feature-settings: 'liga' 1", u"font-feature-settings: \"liga\";"},
      {u"font-feature-settings: 'liga' off, 'dlig' 2",
       u"font-feature-settings: \"liga\" 0, \"dlig\" 2;"},
      {u"font-feature-settings: 'liga' -1",
       u"font-feature-settings: \"liga\" -1;"},
      {u"font-feature-settings: 'liga' calc(1 + 1)",
       u"font-feature-settings: \"liga\" calc(2);"},
      {u"font-variation-settings: normal;"},
      {u"font-variation-settings: 'wght' 400",
       u"font-variation-settings: \"wght\" 400;"},
      {u"font-variation-settings: 'wght' 400.5, 'wdth' -1",
       u"font-variation-settings: \"wght\" 400.5, \"wdth\" -1;"},
      {u"font-language-override: normal;"},
      {u"font-language-override: 'TRK'", u"font-language-override: \"TRK\";"},
      // Only what CSS calls whitespace goes at the end.
      {u"font-language-override: 'TR\\a '", u"font-language-override: \"TR\";"},
      {u"font-language-override: 'TR\\c '",
       u"font-language-override: \"TR\\c \";"},
      {u"font-language-override: '\\d '", u"font-language-override: \"\\d \";"},
      {u"font-palette: normal;"},
      {u"font-palette: light;"},
      {u"font-palette: --a;"},
      {u"font-palette: palette-mix(in lch, normal, dark);"},
      {u"font-palette: palette-mix(in lch shorter hue, --a 30%, --b)",
       u"font-palette: palette-mix(in lch, --a 30%, --b 70%);"},
      {u"font-palette: palette-mix(in srgb, --a 0%, --b 0%);"},
  });
  ExpectRefused(
      {u"font-feature-settings: 'lig'", u"font-feature-settings: liga",
       u"font-feature-settings: 'liga' 1.5",
       u"font-feature-settings: 'lig\\e9 '", u"font-variation-settings: 'wght'",
       u"font-variation-settings: 'wgh' 1",
       u"font-variation-settings: 'wght' on", u"font-language-override: TRK",
       u"font-language-override: 'ENGLISH'", u"font-language-override: ' '",
       u"font-palette: a", u"font-palette: palette-mix(normal, dark)"});
}

TEST(CssFontPropertiesTest, Variants) {
  ExpectDeclarations({
      {u"font-variant: normal",
       u"font-variant-ligatures: normal; font-variant-caps: normal; "
       u"font-variant-numeric: normal; font-variant-east-asian: normal; "
       u"font-variant-alternates: normal; font-variant-position: normal; "
       u"font-variant-emoji: normal;"},
      {u"font-variant: none",
       u"font-variant-ligatures: none; font-variant-caps: normal; "
       u"font-variant-numeric: normal; font-variant-east-asian: normal; "
       u"font-variant-alternates: normal; font-variant-position: normal; "
       u"font-variant-emoji: normal;"},
      {u"font-variant: small-caps",
       u"font-variant-ligatures: normal; font-variant-numeric: normal; "
       u"font-variant-east-asian: normal; font-variant-caps: small-caps; "
       u"font-variant-alternates: normal; font-variant-position: normal; "
       u"font-variant-emoji: normal;"},
      {u"font-variant: common-ligatures small-caps oldstyle-nums jis78 sub",
       u"font-variant-ligatures: common-ligatures; font-variant-numeric: "
       u"oldstyle-nums; font-variant-east-asian: jis78; font-variant-caps: "
       u"small-caps; font-variant-alternates: normal; font-variant-position: "
       u"sub; font-variant-emoji: normal;"},
      {u"font-variant: emoji",
       u"font-variant-ligatures: normal; font-variant-numeric: normal; "
       u"font-variant-east-asian: normal; font-variant-caps: normal; "
       u"font-variant-alternates: normal; font-variant-position: normal; "
       u"font-variant-emoji: emoji;"},
      {u"font-variant: historical-forms text",
       u"font-variant-ligatures: normal; font-variant-numeric: normal; "
       u"font-variant-east-asian: normal; font-variant-caps: normal; "
       u"font-variant-alternates: historical-forms; font-variant-position: "
       u"normal; font-variant-emoji: text;"},
      {u"font-variant-ligatures: normal;"},
      {u"font-variant-ligatures: none;"},
      {u"font-variant-ligatures: no-contextual common-ligatures;"},
      {u"font-variant-numeric: ordinal slashed-zero lining-nums;"},
      {u"font-variant-numeric: tabular-nums diagonal-fractions;"},
      {u"font-variant-east-asian: ruby jis04 full-width",
       u"font-variant-east-asian: jis04 full-width ruby;"},
      {u"font-variant-caps: titling-caps;"},
      {u"font-variant-alternates: normal;"},
      {u"font-variant-alternates: historical-forms;"},
      {u"font-variant-alternates: swash(a) historical-forms stylistic(b)",
       u"font-variant-alternates: stylistic(b) historical-forms swash(a);"},
      {u"font-variant-alternates: styleset(a, b) annotation(c);"},
      {u"font-synthesis: none",
       u"font-synthesis-weight: none; font-synthesis-style: none; "
       u"font-synthesis-small-caps: none;"},
      {u"font-synthesis: weight",
       u"font-synthesis-weight: auto; font-synthesis-style: none; "
       u"font-synthesis-small-caps: none;"},
      {u"font-synthesis: small-caps style weight",
       u"font-synthesis-weight: auto; font-synthesis-style: auto; "
       u"font-synthesis-small-caps: auto;"},
  });
  ExpectRefused(
      {u"font-variant: small-caps all-small-caps",
       u"font-variant: normal small-caps", u"font-variant: none small-caps",
       u"font-variant-ligatures: common-ligatures no-common-ligatures",
       u"font-variant-ligatures: none contextual",
       u"font-variant-numeric: lining-nums oldstyle-nums",
       u"font-variant-east-asian: jis78 jis83", u"font-variant-caps: small",
       u"font-variant-alternates: swash(a, b)",
       u"font-variant-alternates: styleset(a) styleset(b)",
       u"font-variant-alternates: swash(inherit)",
       u"font-synthesis: weight weight", u"font-synthesis: none weight"});
}

// What each of these features changes, which a Persona of an older release may
// have off.
TEST(CssFontPropertiesTest, FeaturesOff) {
  const auto text = [](CssPropertyId property, std::u16string_view value,
                       std::string_view disabled_feature) {
    const scoped_refptr<const CssValue> parsed =
        ParseTestValue(property, value,
                       *MakeTestParserContext(CssParserMode::kHtmlStandardMode,
                                              disabled_feature));
    return parsed ? parsed->CssText() : u"does not parse";
  };
  EXPECT_EQ(u"normal", text(CssPropertyId::kFontStyle, u"oblique 0deg", {}));
  EXPECT_EQ(u"oblique 0deg", text(CssPropertyId::kFontStyle, u"oblique 0deg",
                                  "FontStyleObliqueZeroDegreeAsNormal"));
}

}  // namespace

}  // namespace mitto
