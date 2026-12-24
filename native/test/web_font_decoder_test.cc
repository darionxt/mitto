// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Runs the decoder of web fonts on whole and on broken files:
//
//   web_font_decoder_test native/test/web_font_corpus
//
// The folder holds the fuzz target's seeds. docs/building.md says where each
// comes from: most are fonts of web-platform-tests that Chrome draws text with,
// so they must decode. What the decoder says of other files is what Chrome
// printed for them in Blink's web tests, whose names stand beside them.
//
// It prints each check that fails, and then exits with an error.
//
// Upstream: third_party/blink/renderer/platform/fonts/web_font_decoder_test.cc

#include "mitto/web_fonts/web_font_decoder.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/command_line.h"
#include "base/containers/extend.h"
#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/no_destructor.h"
#include "base/numerics/byte_conversions.h"
#include "build/build_config.h"
#include "mitto/test/sfnt_tables.h"
#include "mitto/test/unit_test.h"

#if BUILDFLAG(IS_WIN)
// This has to come before psapi.h.
#include <windows.h>

#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace mitto::fonts {

namespace {

constexpr size_t kMegabyte = 1024 * 1024;

// The most that a font may unpack to.
constexpr size_t kLimit = 128 * kMegabyte;

base::FilePath& Folder() {
  static base::NoDestructor<base::FilePath> folder;
  return *folder;
}

std::vector<uint8_t> ReadFont(std::string_view name) {
  std::optional<std::vector<uint8_t>> font =
      base::ReadFileToBytes(Folder().AppendASCII(name));
  CHECK(font) << "no " << name << " in " << Folder();
  return *std::move(font);
}

// What Chrome's console says of a file after "OTS parsing error: ", or "" if it
// decodes.
std::string ErrorOf(base::span<const uint8_t> file) {
  return DecodeWebFont(file).error_or(std::string());
}

// The most memory that this process has held so far, in bytes.
size_t PeakMemory() {
#if BUILDFLAG(IS_WIN)
  PROCESS_MEMORY_COUNTERS counters = {};
  CHECK(::GetProcessMemoryInfo(::GetCurrentProcess(), &counters,
                               sizeof(counters)));
  return counters.PeakPagefileUsage;
#else
  rusage usage = {};
  CHECK(getrusage(RUSAGE_SELF, &usage) == 0);
  // How many bytes `ru_maxrss` counts in.
#if BUILDFLAG(IS_APPLE)
  constexpr size_t kUnit = 1;
#else
  constexpr size_t kUnit = 1024;
#endif
  return static_cast<size_t>(usage.ru_maxrss) * kUnit;
#endif
}

// Checks that a file of the folder's becomes one sfnt with the tables that
// every font needs, and that those named in `untouched`, which HarfBuzz checks
// itself, come out as they are in the file, an sfnt whose directory starts at
// `offset`.
void CheckDecodes(std::string_view name,
                  std::initializer_list<const char*> outlines,
                  std::initializer_list<const char*> untouched = {},
                  size_t offset = 0) {
  SCOPED_TRACE(name);
  const std::vector<uint8_t> file = ReadFont(name);
  const auto font = DecodeWebFont(file);
  EXPECT_EQ(font.error_or(std::string()), "");
  ASSERT_TRUE(font.has_value());
  const std::optional<SfntTables> tables =
      ReadSfntTables(base::span(*font.value()));
  ASSERT_TRUE(tables.has_value());
  for (const char* tag :
       {"OS/2", "cmap", "head", "hhea", "hmtx", "maxp", "name", "post"}) {
    EXPECT_TRUE(tables->contains(tag)) << tag;
  }
  for (const char* tag : outlines) {
    EXPECT_TRUE(tables->contains(tag)) << tag;
  }
  if (untouched.size() == 0) {
    return;
  }
  const std::optional<SfntTables> before = ReadSfntTables(file, offset);
  ASSERT_TRUE(before.has_value());
  for (const char* tag : untouched) {
    ASSERT_TRUE(before->contains(tag));
    ASSERT_TRUE(tables->contains(tag));
    EXPECT_TRUE(tables->at(tag) == before->at(tag)) << tag;
  }
}

}  // namespace

// Blink's case has a font that the fuzzer of its OpenType math support found.
// This one has 2,000 tables that all have the same bad tag, of which OTS says
// two things each before it finds that they overlap.
TEST(WebFontDecoderTest, ErrorStringIsBoundedOnPathologicalFont) {
  constexpr uint16_t kTables = 2000;
  std::vector<uint8_t> font = {0, 1, 0, 0};
  base::Extend(font, base::U16ToBigEndian(kTables));
  font.resize(12);
  for (uint16_t i = 0; i < kTables; ++i) {
    base::Extend(font, base::U32ToBigEndian(0x01010101u));
    base::Extend(font, base::U32ToBigEndian(0u));
    base::Extend(font, base::U32ToBigEndian(12u + 16u * kTables));
    base::Extend(font, base::U32ToBigEndian(4u));
  }
  font.resize(font.size() + 4);

  const std::string error = ErrorOf(font);
  EXPECT_TRUE(error.size() >= 4096u) << error.size();
  EXPECT_TRUE(error.size() < 8192u) << error.size();
}

TEST(WebFontDecoderTest, EmptyBufferIsError) {
  // fast/css/fontface-arraybuffer.html
  EXPECT_EQ(ErrorOf({}), "file less than 4 bytes");
}

TEST(WebFontDecoderTest, OtherFilesAreErrors) {
  // fast/css/font-face-data-uri-invalid.html
  EXPECT_EQ(ErrorOf(base::byte_span_from_cstring("This is not a font.")),
            "invalid sfntVersion: 1416128883");
  // virtual/text-antialias/custom-font-data-crash.html, which is its own font.
  EXPECT_EQ(ErrorOf(base::byte_span_from_cstring("<!DOCTYPE html>\n<html>\n")),
            "invalid sfntVersion: 1008813135");
  // images/style-access-during-imageChanged-crash.html, whose font is a PNG.
  EXPECT_EQ(ErrorOf(base::byte_span_from_cstring("\x89PNG\r\n\x1a\n")),
            "invalid sfntVersion: -1991225785");
}

TEST(WebFontDecoderTest, DecodesEachFormat) {
  CheckDecodes("woff2", {"glyf", "loca"});
  CheckDecodes("woff_truetype", {"glyf", "loca"});
  CheckDecodes("woff_cff", {"CFF "});
  CheckDecodes("truetype_color", {"glyf", "loca"}, {"COLR", "CPAL"});
  CheckDecodes(
      "truetype_variable", {"glyf", "loca"},
      {"GDEF", "GPOS", "GSUB", "HVAR", "MVAR", "STAT", "fvar", "gvar"});
}

// Of the sample's three fonts, the first is the one without a weight axis.
TEST(WebFontDecoderTest, CollectionGivesItsFirstFont) {
  const std::vector<uint8_t> file = ReadFont("collection");
  const uint32_t first =
      base::U32FromBigEndian(base::span(file).subspan(12u).first<4u>());
  CheckDecodes("collection", {"glyf", "loca"}, {"GDEF", "GPOS", "GSUB"}, first);
  const auto font = DecodeWebFont(file);
  ASSERT_TRUE(font.has_value());
  const std::optional<SfntTables> tables =
      ReadSfntTables(base::span(*font.value()));
  ASSERT_TRUE(tables.has_value());
  EXPECT_FALSE(tables->contains("fvar"));
}

TEST(WebFontDecoderTest, CollectionOfNothingIsAnError) {
  constexpr uint8_t kNone[] = {'t', 't', 'c', 'f', 0, 1, 0, 0, 0, 0, 0, 0};
  EXPECT_NE(ErrorOf(kNone), "");
}

TEST(WebFontDecoderTest, HalfAFileIsAnError) {
  for (const char* name : {"collection", "truetype_color", "truetype_variable",
                           "woff2", "woff_cff", "woff_truetype"}) {
    SCOPED_TRACE(name);
    const std::vector<uint8_t> file = ReadFont(name);
    EXPECT_NE(ErrorOf(base::span(file).first(file.size() / 2)), "");
  }
}

// `woff2_bomb` is a font of 856 bytes with a table of 129 MiB, which Chrome
// refuses by the size that the file gives. The same file with a small size
// there still has the table's in its directory, which woff2 must not believe
// either. Neither may take the memory first.
TEST(WebFontDecoderTest, RefusesAFontTooLargeUnpackedBeforeItTakesTheMemory) {
  std::vector<uint8_t> bomb = ReadFont("woff2_bomb");
  EXPECT_TRUE(bomb.size() < 1024u);
  // Where a WOFF2 says how large the font is that it unpacks to.
  base::span<uint8_t, 4> size = base::span(bomb).subspan(16u).first<4u>();
  EXPECT_TRUE(base::U32FromBigEndian(size) > kLimit);

  const size_t before = PeakMemory();
  EXPECT_NE(ErrorOf(bomb), "");
  size.copy_from(base::U32ToBigEndian(4096u));
  EXPECT_NE(ErrorOf(bomb), "");
  EXPECT_TRUE(PeakMemory() - before < 16 * kMegabyte)
      << (PeakMemory() - before);

  // The same measure sees memory that is taken. What takes it here is a file
  // that is too large itself, which is refused unread: a small one of zeros
  // ends with another error.
  const std::vector<uint8_t> large(kLimit + 1, 0);
  EXPECT_TRUE(PeakMemory() - before > 64 * kMegabyte)
      << (PeakMemory() - before);
  EXPECT_NE(ErrorOf(large), "");
  EXPECT_NE(ErrorOf(large), ErrorOf(base::span(large).first(4096u)));
}

}  // namespace mitto::fonts

int main(int argc, char** argv) {
  base::CommandLine::Init(argc, argv);
  const base::CommandLine::StringVector arguments =
      base::CommandLine::ForCurrentProcess()->GetArgs();
  if (arguments.size() != 1) {
    fprintf(stderr, "usage: web_font_decoder_test FOLDER\n");
    return 2;
  }
  mitto::fonts::Folder() = base::FilePath(arguments[0]);
  return mitto::unit_test::RunAllTests(/*filter=*/"");
}
