// The texts of the style sheets that Chrome brings, as its build puts them into
// its resources: without comments, and with the icons that they name in data:
// URLs. Nothing but default_style_sheets.cc reads them.

#ifndef MITTO_STYLE_SHEETS_SHEETS_H_
#define MITTO_STYLE_SHEETS_SHEETS_H_

namespace mitto::sheets {

extern const char kHtmlSheet[];
// What input types that are of several fields add to it.
extern const char kInputMultipleFieldsSheet[];
extern const char kQuirksSheet[];
extern const char kSvgSheet[];
extern const char kMathMlSheet[];
extern const char kCapabilityElementSheet[];
extern const char kJsonDocumentSheet[];
extern const char kMarkerSheet[];
extern const char kScrollButtonSheet[];
extern const char kScrollMarkerSheet[];
extern const char kViewTransitionSheet[];

}  // namespace mitto::sheets

#endif  // MITTO_STYLE_SHEETS_SHEETS_H_
