// The fonts of our own that a page loads in the tests, as tools/fonts/loaded.py
// makes them. Chrome's answers for them are what the tests compare with.

#ifndef MITTO_TEST_FONTS_LOADED_FONTS_H_
#define MITTO_TEST_FONTS_LOADED_FONTS_H_

// clang-format off
#include <hb.h>
#include <hb-cplusplus.hh>
// clang-format on
#include <stdint.h>

#include <string_view>

#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/fonts/font_custom_platform_data.h"

namespace mitto::fonts {

// A font's file, by its name there without an extension.
base::span<const uint8_t> GetLoadedFont(std::string_view name);

// The font as HarfBuzz has it. A blob or a face of its own for each call.
hb::unique_ptr<hb_blob_t> CreateBlob(base::span<const uint8_t> bytes);
hb::unique_ptr<hb_face_t> CreateLoadedFace(std::string_view name);

// The font as a page has it once it has loaded the file.
scoped_refptr<const FontCustomPlatformData> CreateLoadedFont(
    std::string_view name);

}  // namespace mitto::fonts

#endif  // MITTO_TEST_FONTS_LOADED_FONTS_H_
