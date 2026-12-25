// Feeds any bytes to the decoder of web fonts, as a page's server or script
// gives them: to OTS, and through it to woff2, brotli and zlib.
//
// A file that decodes must give one sfnt, no larger than the limit, whose
// tables all lie in it.

#include <stddef.h>
#include <stdint.h>

#include "base/check.h"
#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "mitto/test/sfnt_tables.h"
#include "mitto/web_fonts/web_font_decoder.h"

namespace {

// The decoder's own limit in a fuzzing build, as Blink has it.
constexpr size_t kLimit = 30 * 1024 * 1024;

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  // SAFETY: libFuzzer says `data` holds `size` bytes.
  const auto font =
      mitto::fonts::DecodeWebFont(UNSAFE_BUFFERS(base::span(data, size)));
  if (!font.has_value()) {
    return 0;
  }
  const base::span<const uint8_t> sfnt(*font.value());
  CHECK_LE(sfnt.size(), kLimit);
  CHECK(mitto::ReadSfntTables(sfnt));
  return 0;
}
