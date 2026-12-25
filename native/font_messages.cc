#include "mitto/font_messages.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/strings/string_view_util.h"
#include "mitto/message_coding.h"
#include "mitto/page_messages.h"

namespace mitto {

namespace {

void WriteFace(MessageWriter& writer, const fonts::FaceFile& face) {
  writer.Raw(base::as_string_view(base::span(face.sha256)));
  writer.U32(face.size);
  writer.U32(face.index);
}

bool ReadFace(MessageReader& reader, fonts::FaceFile& face) {
  return std::ranges::all_of(
             face.sha256,
             [&reader](uint8_t& byte) { return reader.Byte(byte); }) &&
         reader.U32(face.size) && reader.U32(face.index);
}

// The payload's size with the tables of `answer`: a face, a byte, and a tag and
// a size before each table.
size_t SizeOf(const fonts::FontTables& tables) {
  size_t size = sizeof(fonts::FaceFile::sha256) + 2 * sizeof(uint32_t) + 1;
  for (const auto& [tag, bytes] : tables) {
    size += 2 * sizeof(uint32_t) + bytes.size();
  }
  return size;
}

}  // namespace

PageFontTables::PageFontTables() = default;
PageFontTables::PageFontTables(PageFontTables&&) = default;
PageFontTables& PageFontTables::operator=(PageFontTables&&) = default;
PageFontTables::~PageFontTables() = default;

std::string EncodeFontQuestion(const fonts::FaceFile& face) {
  MessageWriter writer;
  WriteFace(writer, face);
  return writer.Take();
}

std::string EncodeFontAnswer(const PageFontTables& answer) {
  MessageWriter writer;
  WriteFace(writer, answer.face);
  const bool has_copy =
      answer.tables && SizeOf(*answer.tables) <= kMaxPayloadSize;
  writer.Bool(has_copy);
  if (has_copy) {
    for (const auto& [tag, bytes] : *answer.tables) {
      writer.U32(tag);
      writer.Sized(base::as_string_view(base::span(bytes)));
    }
  }
  return writer.Take();
}

base::expected<fonts::FaceFile, std::string> ReadFontQuestion(
    std::string_view payload) {
  MessageReader reader(payload);
  fonts::FaceFile face;
  if (!ReadFace(reader, face) || !reader.AtEnd()) {
    return base::unexpected("a malformed question for the tables of a font");
  }
  return face;
}

base::expected<PageFontTables, std::string> ReadFontAnswer(
    std::string_view payload) {
  MessageReader reader(payload);
  PageFontTables answer;
  bool has_copy = false;
  if (!ReadFace(reader, answer.face) || !reader.Bool(has_copy)) {
    return base::unexpected("malformed tables of a font");
  }
  if (!has_copy) {
    if (!reader.AtEnd()) {
      return base::unexpected("tables of a font that has no copy");
    }
    return answer;
  }
  std::vector<std::pair<uint32_t, std::vector<uint8_t>>> tables;
  while (!reader.AtEnd()) {
    uint32_t tag = 0;
    std::string bytes;
    if (!reader.U32(tag) || !reader.Sized(bytes)) {
      return base::unexpected("malformed tables of a font");
    }
    if (!std::ranges::contains(fonts::kTextTables, tag)) {
      return base::unexpected("a table of a font that no text is measured by");
    }
    if (!tables.empty() && tag <= tables.back().first) {
      return base::unexpected("tables of a font out of their order");
    }
    tables.emplace_back(tag, base::ToVector(base::as_byte_span(bytes)));
  }
  answer.tables.emplace(base::sorted_unique, std::move(tables));
  return answer;
}

}  // namespace mitto
