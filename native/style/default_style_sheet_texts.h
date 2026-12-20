// The texts of the style sheets that Chrome brings, as Blink's files have them,
// with the icons that they name in data: URLs. embed_style_sheets.py writes
// them into the program, and default_style_sheets.cc parses them.

#ifndef MITTO_STYLE_DEFAULT_STYLE_SHEET_TEXTS_H_
#define MITTO_STYLE_DEFAULT_STYLE_SHEET_TEXTS_H_

namespace mitto {

extern const char kCapabilityElementSheet[];
extern const char kForcedColorsSheet[];
extern const char kHtmlSheet[];
extern const char kInputMultipleFieldsSheet[];
extern const char kJsonDocumentSheet[];
extern const char kMarkerSheet[];
extern const char kMathmlSheet[];
extern const char kQuirksSheet[];
extern const char kScrollButtonSheet[];
extern const char kScrollMarkerSheet[];
extern const char kSvgSheet[];
extern const char kTransitionSheet[];

}  // namespace mitto

#endif  // MITTO_STYLE_DEFAULT_STYLE_SHEET_TEXTS_H_
