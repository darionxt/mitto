// Makes the font of a style out of what the font properties compute to.
//
// Upstream: third_party/blink/renderer/core/css/resolver/font_builder.h
// Upstream: third_party/blink/renderer/core/css/resolver/font_builder.cc

#ifndef MITTO_STYLE_FONT_BUILDER_H_
#define MITTO_STYLE_FONT_BUILDER_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/stack_allocated.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_description.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"

namespace mitto {

class FontBuilder {
  STACK_ALLOCATED();

 public:
  // A computed font-size. A keyword, as FontSizeKeyword() numbers it, stands
  // for a size that depends on the family, so `value` is 0 beside one.
  struct Size {
    uint8_t keyword = 0;
    float value = 0;
    bool is_absolute = false;
  };
  struct Family {
    Family();
    Family(const Family&);
    Family& operator=(const Family&);
    ~Family();

    std::vector<fonts::FontFamily> families;
    StyleFontDescription::GenericFamily generic_family =
        StyleFontDescription::GenericFamily::kNone;
  };

  // `builder` gets the fonts, and `cache` has the Machine's.
  FontBuilder(ComputedStyleBuilder& builder,
              fonts::FontCache& cache,
              bool quirks_mode);
  FontBuilder(const FontBuilder&) = delete;
  FontBuilder& operator=(const FontBuilder&) = delete;
  ~FontBuilder();

  static Family InitialFamily();
  static Size InitialSize();

  // What the next font has that no setter below is for. It must not be kept
  // past CreateFont().
  StyleFontDescription& Description();
  void SetFamily(Family family);
  // Ignores a negative size.
  void SetSize(const Size& size);

  // The fonts of the style have its effective zoom, which changed.
  void DidChangeEffectiveZoom() { zoom_changed_ = true; }

  // Gives the style its font, if any of the above changed it.
  void CreateFont(const ComputedStyle& parent_style);
  // Gives the style the font that a document has before any rule, which keeps
  // the language alone of what the style has.
  void CreateInitialFont();
  // Gives the style its font with another spacing between letters or words,
  // after CreateFont().
  void SetLetterSpacing(Length spacing);
  void SetWordSpacing(Length spacing);

 private:
  void Finish(StyleFontDescription description,
              const StyleFontDescription& parent_description);

  ComputedStyleBuilder& builder_;
  fonts::FontCache& cache_;
  const bool quirks_mode_;
  // The style's description with the changes, once there is one.
  std::optional<StyleFontDescription> description_;
  bool zoom_changed_ = false;
};

}  // namespace mitto

#endif  // MITTO_STYLE_FONT_BUILDER_H_
