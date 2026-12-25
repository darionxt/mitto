// The messages about the caller's own copies of Windows' font files: a Page
// asks for the tables of a face, and its Session answers with them, or that the
// caller has no copy of the file. Two types carry them, kGetFontTables to the
// Session and kFontTables to the Page. The library reads what a Page sends as
// hostile input, so each payload is checked here before it acts on it.
//
// docs/runtime.md describes each message.

#ifndef MITTO_FONT_MESSAGES_H_
#define MITTO_FONT_MESSAGES_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/types/expected.h"
#include "mitto/fonts/font_tables.h"

namespace mitto {

struct PageFontTables {
  PageFontTables();
  PageFontTables(PageFontTables&&);
  PageFontTables& operator=(PageFontTables&&);
  ~PageFontTables();

  // The face that the Page asked for.
  fonts::FaceFile face;
  // Its tables, or nullopt without a copy of its file.
  std::optional<fonts::FontTables> tables;
};

std::string EncodeFontQuestion(const fonts::FaceFile& face);

// Tables that do not fit in a frame go as no copy, by which the Page measures
// the face's text by its Machine's numbers. No file of Windows' has as many.
std::string EncodeFontAnswer(const PageFontTables& answer);

// Any file and face: which ones a Page may ask for, only the library knows.
base::expected<fonts::FaceFile, std::string> ReadFontQuestion(
    std::string_view payload);

// The tables are some of fonts::kTextTables, in that order. What they hold is
// left to those who read them.
base::expected<PageFontTables, std::string> ReadFontAnswer(
    std::string_view payload);

}  // namespace mitto

#endif  // MITTO_FONT_MESSAGES_H_
