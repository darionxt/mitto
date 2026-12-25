#include "mitto/test/fonts/loaded_fonts.h"

#include <stddef.h>

#include <algorithm>

#include "base/check.h"
#include "base/compiler_specific.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/memory/ref_counted_memory.h"

// BUILD.gn embeds the files under these names.
extern "C" {
extern const uint8_t mitto_loaded_font_avar2[];
extern const uint64_t mitto_loaded_font_avar2_size;
extern const uint8_t mitto_loaded_font_avar2_hinted[];
extern const uint64_t mitto_loaded_font_avar2_hinted_size;
extern const uint8_t mitto_loaded_font_cbdt[];
extern const uint64_t mitto_loaded_font_cbdt_size;
extern const uint8_t mitto_loaded_font_cff[];
extern const uint64_t mitto_loaded_font_cff_size;
extern const uint8_t mitto_loaded_font_cff2[];
extern const uint64_t mitto_loaded_font_cff2_size;
extern const uint8_t mitto_loaded_font_cjk[];
extern const uint64_t mitto_loaded_font_cjk_size;
extern const uint8_t mitto_loaded_font_colr0[];
extern const uint64_t mitto_loaded_font_colr0_size;
extern const uint8_t mitto_loaded_font_colr1[];
extern const uint64_t mitto_loaded_font_colr1_size;
extern const uint8_t mitto_loaded_font_heights[];
extern const uint64_t mitto_loaded_font_heights_size;
extern const uint8_t mitto_loaded_font_hinted[];
extern const uint64_t mitto_loaded_font_hinted_size;
extern const uint8_t mitto_loaded_font_plain[];
extern const uint64_t mitto_loaded_font_plain_size;
extern const uint8_t mitto_loaded_font_sbix[];
extern const uint64_t mitto_loaded_font_sbix_size;
extern const uint8_t mitto_loaded_font_typo[];
extern const uint64_t mitto_loaded_font_typo_size;
extern const uint8_t mitto_loaded_font_variable[];
extern const uint64_t mitto_loaded_font_variable_size;
extern const uint8_t mitto_loaded_font_variable_plain[];
extern const uint64_t mitto_loaded_font_variable_plain_size;
extern const uint8_t mitto_loaded_font_zeros[];
extern const uint64_t mitto_loaded_font_zeros_size;
}

namespace mitto::fonts {

namespace {

struct LoadedFont {
  std::string_view name;
  const uint8_t* data;
  // RAW_PTR_EXCLUSION: a constant of the program, in a constexpr table.
  RAW_PTR_EXCLUSION const uint64_t* size;
};

constexpr LoadedFont kLoadedFonts[] = {
    {"avar2", mitto_loaded_font_avar2, &mitto_loaded_font_avar2_size},
    {"avar2-hinted", mitto_loaded_font_avar2_hinted,
     &mitto_loaded_font_avar2_hinted_size},
    {"cbdt", mitto_loaded_font_cbdt, &mitto_loaded_font_cbdt_size},
    {"cff", mitto_loaded_font_cff, &mitto_loaded_font_cff_size},
    {"cff2", mitto_loaded_font_cff2, &mitto_loaded_font_cff2_size},
    {"cjk", mitto_loaded_font_cjk, &mitto_loaded_font_cjk_size},
    {"colr0", mitto_loaded_font_colr0, &mitto_loaded_font_colr0_size},
    {"colr1", mitto_loaded_font_colr1, &mitto_loaded_font_colr1_size},
    {"heights", mitto_loaded_font_heights, &mitto_loaded_font_heights_size},
    {"hinted", mitto_loaded_font_hinted, &mitto_loaded_font_hinted_size},
    {"plain", mitto_loaded_font_plain, &mitto_loaded_font_plain_size},
    {"sbix", mitto_loaded_font_sbix, &mitto_loaded_font_sbix_size},
    {"typo", mitto_loaded_font_typo, &mitto_loaded_font_typo_size},
    {"variable", mitto_loaded_font_variable, &mitto_loaded_font_variable_size},
    {"variable-plain", mitto_loaded_font_variable_plain,
     &mitto_loaded_font_variable_plain_size},
    {"zeros", mitto_loaded_font_zeros, &mitto_loaded_font_zeros_size},
};

}  // namespace

base::span<const uint8_t> GetLoadedFont(std::string_view name) {
  const LoadedFont* const font =
      std::ranges::find(kLoadedFonts, name, &LoadedFont::name);
  CHECK(font != std::ranges::end(kLoadedFonts)) << name;
  // SAFETY: embed_data.py writes the size of the file beside its bytes.
  return UNSAFE_BUFFERS(
      base::span(font->data, static_cast<size_t>(*font->size)));
}

hb::unique_ptr<hb_blob_t> CreateBlob(base::span<const uint8_t> bytes) {
  const auto chars = base::as_chars(bytes);
  return hb::unique_ptr<hb_blob_t>(
      hb_blob_create(chars.data(), static_cast<unsigned int>(chars.size()),
                     HB_MEMORY_MODE_DUPLICATE, /*user_data=*/nullptr,
                     /*destroy=*/nullptr));
}

hb::unique_ptr<hb_face_t> CreateLoadedFace(std::string_view name) {
  return hb::unique_ptr<hb_face_t>(
      hb_face_create(CreateBlob(GetLoadedFont(name)).get(), 0));
}

scoped_refptr<const FontCustomPlatformData> CreateLoadedFont(
    std::string_view name) {
  scoped_refptr<const FontCustomPlatformData> font =
      FontCustomPlatformData::Create(
          base::MakeRefCounted<base::RefCountedStaticMemory>(
              GetLoadedFont(name)));
  CHECK(font) << name;
  return font;
}

}  // namespace mitto::fonts
