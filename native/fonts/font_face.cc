#include "mitto/fonts/font_face.h"

namespace mitto::fonts {

FontFace::FontFace(uint32_t index, int32_t units_per_em, uint32_t glyphs)
    : index_(index), units_per_em_(units_per_em), glyphs_(glyphs) {}

FontFace::~FontFace() = default;

const MachineFace* FontFace::AsMachineFace() const {
  return nullptr;
}

const LoadedFace* FontFace::AsLoadedFace() const {
  return nullptr;
}

}  // namespace mitto::fonts
