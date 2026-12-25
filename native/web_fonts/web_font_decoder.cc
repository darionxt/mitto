// Copyright (C) 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/platform/fonts/web_font_decoder.cc

#include "mitto/web_fonts/web_font_decoder.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#include <string>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted_memory.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/byte_conversions.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/stringprintf.h"
#include "base/strings/utf_string_conversions.h"
#include "base/types/expected.h"
#include "third_party/ots/src/include/opentype-sanitiser.h"
#include "third_party/ots/src/include/ots-memory-stream.h"

namespace mitto::fonts {

namespace {

#ifdef FUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION
constexpr size_t kMaxDecompressedSizeMb = 30;
#else
constexpr size_t kMaxDecompressedSizeMb = 128;
#endif

constexpr size_t kMaxDecompressedSize = kMaxDecompressedSizeMb * 1024 * 1024;

// OTS can say much of a malformed font. Once its messages are this long, no
// more are added.
constexpr size_t kMaxErrorLength = 4096;

// The font that OTS writes, in the stream that it writes it to.
class SanitizedFont final : public base::RefCountedMemory {
 public:
  explicit SanitizedFont(size_t initial_size)
      : stream_(initial_size, kMaxDecompressedSize) {}
  SanitizedFont(const SanitizedFont&) = delete;
  SanitizedFont& operator=(const SanitizedFont&) = delete;

  ots::OTSStream* stream() { return &stream_; }

 private:
  ~SanitizedFont() override = default;

  // base::RefCountedMemory:
  base::span<const uint8_t> AsSpan() const LIFETIME_BOUND override {
    // SAFETY: The stream holds as many bytes from get() on as it is at.
    return UNSAFE_BUFFERS(
        base::span(static_cast<const uint8_t*>(stream_.get()),
                   base::checked_cast<size_t>(stream_.Tell())));
  }

  ots::ExpandingMemoryStream stream_;
};

// BlinkOTSContext: which tables OTS leaves to others, and what it says.
class OtsContext final : public ots::OTSContext {
 public:
  // ots::OTSContext:
  PRINTF_FORMAT(3, 4)
  void Message(int level, const char* format, ...) override;
  ots::TableAction GetTableAction(uint32_t tag) override;

  std::string GetErrorString() const;

 private:
  // Latin-1, as Blink reads the messages, which can hold bytes of the font.
  std::string errors_;
};

void OtsContext::Message(int level, const char* format, ...) {
  if (errors_.size() >= kMaxErrorLength) {
    return;
  }

  std::string message;
  va_list args;
  va_start(args, format);
  // SAFETY: OTS gives the arguments that its format names.
  UNSAFE_BUFFERS(base::StringAppendV(&message, format, args));
  va_end(args);

  if (!errors_.empty()) {
    errors_ += '\n';
  }
  errors_ += message.empty() ? "Unspecified OTS Error" : message;
}

ots::TableAction OtsContext::GetTableAction(uint32_t tag) {
  switch (tag) {
    // Colors of emoji and other glyphs.
    case OTS_TAG('C', 'B', 'D', 'T'):
    case OTS_TAG('C', 'B', 'L', 'C'):
    case OTS_TAG('C', 'O', 'L', 'R'):
    case OTS_TAG('C', 'P', 'A', 'L'):
    case OTS_TAG('C', 'F', 'F', '2'):
    case OTS_TAG('s', 'b', 'i', 'x'):
    case OTS_TAG('S', 'T', 'A', 'T'):
    // Tables that HarfBuzz reads, which checks them itself.
    case OTS_TAG('a', 'v', 'a', 'r'):
    case OTS_TAG('B', 'A', 'S', 'E'):
    case OTS_TAG('c', 'v', 'a', 'r'):
    case OTS_TAG('f', 'v', 'a', 'r'):
    case OTS_TAG('g', 'v', 'a', 'r'):
    case OTS_TAG('H', 'V', 'A', 'R'):
    case OTS_TAG('M', 'V', 'A', 'R'):
    case OTS_TAG('V', 'V', 'A', 'R'):
    case OTS_TAG('G', 'D', 'E', 'F'):
    case OTS_TAG('G', 'P', 'O', 'S'):
    case OTS_TAG('G', 'S', 'U', 'B'):
      return ots::TABLE_ACTION_PASSTHRU;
    default:
      return ots::TABLE_ACTION_DEFAULT;
  }
}

std::string OtsContext::GetErrorString() const {
  std::u16string text;
  text.reserve(errors_.size());
  for (const char c : errors_) {
    text.push_back(static_cast<unsigned char>(c));
  }
  return base::UTF16ToUTF8(text);
}

bool IsCollection(base::span<const uint8_t> sfnt) {
  return sfnt.size() >= 4u && base::U32FromBigEndian(sfnt.first<4u>()) ==
                                  OTS_TAG('t', 't', 'c', 'f');
}

}  // namespace

base::expected<scoped_refptr<const base::RefCountedMemory>, std::string>
DecodeWebFont(base::span<const uint8_t> file) {
  if (file.size() > kMaxDecompressedSize) {
    return base::unexpected(
        base::StrCat({"Web font size more than ",
                      base::NumberToString(kMaxDecompressedSizeMb), "MB"}));
  }

  // OTS unpacks WOFF and WOFF2 itself. It refuses a file that says it unpacks
  // to more than the stream takes before it makes room for that.
  OtsContext context;
  auto font = base::MakeRefCounted<SanitizedFont>(file.size());
  if (!context.Process(font->stream(), file.data(), file.size())) {
    return base::unexpected(context.GetErrorString());
  }

  if (IsCollection(base::span(*font))) {
    // Every font of a collection has to pass, as in Chrome, which then makes
    // its typeface of the first. A collection of none passes, and fails there.
    font = base::MakeRefCounted<SanitizedFont>(file.size());
    if (!context.Process(font->stream(), file.data(), file.size(),
                         /*index=*/0)) {
      return base::unexpected(
          "Unable to instantiate font face from font data.");
    }
  }
  return font;
}

}  // namespace mitto::fonts
