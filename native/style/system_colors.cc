#include "mitto/style/system_colors.h"

#include "base/notreached.h"

namespace mitto {

namespace {

// What AddCssSystemColorMixer() puts in a page's color provider.
struct ProvidedColors {
  RGBA32 active_text;
  RGBA32 button_face;
  RGBA32 button_text;
  RGBA32 field;
  RGBA32 field_text;
  RGBA32 gray_text;
  RGBA32 highlight;
  RGBA32 highlight_text;
  RGBA32 link_text;
  RGBA32 visited_text;
  RGBA32 window;
  RGBA32 window_text;
};

// What GetSysColor() gives on a Windows with no contrast theme, which Chrome
// takes in the light color scheme alone.
constexpr ProvidedColors kLightColors = {
    .active_text = 0xFF0066CC,
    .button_face = 0xFFF0F0F0,
    .button_text = 0xFF000000,
    .field = 0xFFFFFFFF,
    .field_text = 0xFF000000,
    .gray_text = 0xFF6D6D6D,
    .highlight = 0xFF0078D7,
    .highlight_text = 0xFFFFFFFF,
    .link_text = 0xFF0066CC,
    .visited_text = 0xFF0066CC,
    .window = 0xFFFFFFFF,
    .window_text = 0xFF000000,
};

// CompleteDefaultCssSystemColorDefinition().
constexpr ProvidedColors kDarkColors = {
    .active_text = 0xFFFF0000,
    .button_face = 0xFF6B6B6B,
    .button_text = 0xFFFFFFFF,
    .field = 0xFF3B3B3B,
    .field_text = 0xFFFFFFFF,
    .gray_text = 0xFF808080,
    .highlight = 0xFF1967D2,
    .highlight_text = 0xFFFFFFFF,
    .link_text = 0xFF9E9EFF,
    .visited_text = 0xFFD0ADF0,
    .window = 0xFF121212,
    .window_text = 0xFFFFFFFF,
};

constexpr RGBA32 kActiveSelection = 0xFF1967D2;
constexpr RGBA32 kActiveSelectionText = 0xFFFFFFFF;
constexpr RGBA32 kInactiveSelection = 0xFFC8C8C8;
constexpr RGBA32 kInactiveSelectionText = 0xFF323232;
constexpr RGBA32 kActiveListBoxSelectionDark = 0xFF99C8FF;
constexpr RGBA32 kActiveListBoxSelectionTextDark = 0xFF3B3B3B;
constexpr RGBA32 kInactiveListBoxSelectionDark = 0x4D3B3B3B;
constexpr RGBA32 kInactiveListBoxSelectionTextDark = 0xFF323232;

// GetAccentColorOrDefault(): the system's own is for installed web apps alone.
constexpr RGBA32 kAccent = 0xFF0075FF;

// DefaultSystemColor(), of a keyword that the color provider has nothing for.
Color ThemeColor(CssValueId keyword, bool is_dark) {
  switch (keyword) {
    case CssValueId::kAccentcolor:
      return Color::FromRGBA32(kAccent);
    case CssValueId::kAccentcolortext:
      return Color::kWhite;
    case CssValueId::kInactivecaptiontext:
      return Color::FromRGBA32(0xFF808080);
    case CssValueId::kMark:
      return Color::FromRGBA32(0xFFFFFF00);
    case CssValueId::kMarktext:
      return Color::kBlack;
    case CssValueId::kText:
      return is_dark ? Color::kWhite : Color::kBlack;
    case CssValueId::kSelecteditem:
    case CssValueId::kInternalActiveListBoxSelection:
      return Color::FromRGBA32(is_dark ? kActiveListBoxSelectionDark
                                       : kActiveSelection);
    case CssValueId::kSelecteditemtext:
    case CssValueId::kInternalActiveListBoxSelectionText:
      return Color::FromRGBA32(is_dark ? kActiveListBoxSelectionTextDark
                                       : kActiveSelectionText);
    case CssValueId::kInternalInactiveListBoxSelection:
      return Color::FromRGBA32(is_dark ? kInactiveListBoxSelectionDark
                                       : kInactiveSelection);
    case CssValueId::kInternalInactiveListBoxSelectionText:
      return Color::FromRGBA32(is_dark ? kInactiveListBoxSelectionTextDark
                                       : kInactiveSelectionText);
    case CssValueId::kInternalSpellingErrorColor:
      return Color(255, 0, 0);
    case CssValueId::kInternalGrammarErrorColor:
      return Color(192, 192, 192);
    case CssValueId::kInternalSearchColor:
      return Color(255, 255, 0);
    case CssValueId::kInternalCurrentSearchColor:
      return Color(255, 150, 50);
    case CssValueId::kInternalSearchTextColor:
    case CssValueId::kInternalCurrentSearchTextColor:
      return Color::kBlack;
    default:
      NOTREACHED();
  }
}

}  // namespace

Color SystemColor(CssValueId keyword, bool is_dark) {
  const ProvidedColors& colors = is_dark ? kDarkColors : kLightColors;
  // The keywords that are deprecated are those that stand under a comment:
  // https://drafts.csswg.org/css-color-4/#deprecated-system-colors
  switch (keyword) {
    case CssValueId::kActivetext:
      return Color::FromRGBA32(colors.active_text);
    case CssValueId::kButtonface:
    // Deprecated.
    case CssValueId::kButtonhighlight:
    case CssValueId::kButtonshadow:
    case CssValueId::kThreedface:
      return Color::FromRGBA32(colors.button_face);
    case CssValueId::kButtonborder:
    case CssValueId::kButtontext:
    // Deprecated.
    case CssValueId::kActiveborder:
    case CssValueId::kInactiveborder:
    case CssValueId::kThreeddarkshadow:
    case CssValueId::kThreedhighlight:
    case CssValueId::kThreedlightshadow:
    case CssValueId::kThreedshadow:
    case CssValueId::kWindowframe:
      return Color::FromRGBA32(colors.button_text);
    case CssValueId::kField:
      return Color::FromRGBA32(colors.field);
    case CssValueId::kFieldtext:
      return Color::FromRGBA32(colors.field_text);
    case CssValueId::kGraytext:
      return Color::FromRGBA32(colors.gray_text);
    case CssValueId::kHighlight:
      return Color::FromRGBA32(colors.highlight);
    case CssValueId::kHighlighttext:
      return Color::FromRGBA32(colors.highlight_text);
    case CssValueId::kLinktext:
      return Color::FromRGBA32(colors.link_text);
    case CssValueId::kVisitedtext:
      return Color::FromRGBA32(colors.visited_text);
    case CssValueId::kCanvas:
    // Deprecated.
    case CssValueId::kActivecaption:
    case CssValueId::kAppworkspace:
    case CssValueId::kBackground:
    case CssValueId::kInactivecaption:
    case CssValueId::kInfobackground:
    case CssValueId::kMenu:
    case CssValueId::kScrollbar:
    case CssValueId::kWindow:
      return Color::FromRGBA32(colors.window);
    case CssValueId::kCanvastext:
    // Deprecated.
    case CssValueId::kCaptiontext:
    case CssValueId::kInfotext:
    case CssValueId::kMenutext:
    case CssValueId::kWindowtext:
      return Color::FromRGBA32(colors.window_text);
    default:
      return ThemeColor(keyword, is_dark);
  }
}

Color FocusRingColor(bool is_dark) {
  return is_dark ? Color::FromRGB(0xEE, 0xEE, 0xEE)
                 : Color::FromRGB(0x10, 0x10, 0x10);
}

Color TextLinkColors::TextColor(bool is_dark) const {
  return text.value_or(is_dark ? Color::kWhite : Color::kBlack);
}

Color TextLinkColors::LinkColor(bool is_dark) const {
  return link.value_or(is_dark ? Color::FromRGB(158, 158, 255)
                               : Color::FromRGB(0, 0, 238));
}

Color TextLinkColors::ActiveLinkColor(bool is_dark) const {
  return active_link.value_or(is_dark ? Color::FromRGB(255, 158, 158)
                                      : Color::FromRGB(255, 0, 0));
}

}  // namespace mitto
