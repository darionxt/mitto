// Copyright 2017 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/fonts/opentype/font_format_check.cc
// Upstream: third_party/blink/renderer/platform/fonts/opentype/format_check.rs
// Upstream: third_party/blink/renderer/platform/fonts/web_font_typeface_factory.cc

#include "mitto/fonts/font_format_check.h"

#include <optional>

// clang-format off
#include <hb.h>
#include <hb-cplusplus.hh>
// clang-format on

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/numerics/byte_conversions.h"
#include "mitto/fonts/font_tables.h"

namespace mitto::fonts {

namespace {

// The number that a table starts with, or nullopt if the font has no such
// table. `COLR` has its version there, and `avar` the major one of its two.
std::optional<uint16_t> GetVersion(const hb_face_t& face, hb_tag_t tag) {
  const hb::unique_ptr<hb_blob_t> table(hb_face_reference_table(&face, tag));
  unsigned int length = 0;
  const char* const data = hb_blob_get_data(table.get(), &length);
  // SAFETY: HarfBuzz gives the length of the blob with its data.
  const auto bytes = base::as_bytes(UNSAFE_BUFFERS(base::span(data, length)));
  if (bytes.size() < 2u) {
    return std::nullopt;
  }
  return base::U16FromBigEndian(bytes.first<2u>());
}

bool HasTable(const hb_face_t& face, hb_tag_t tag) {
  const hb::unique_ptr<hb_blob_t> table(hb_face_reference_table(&face, tag));
  return hb_blob_get_length(table.get()) != 0;
}

}  // namespace

FontEngine GetFontEngine(const hb_face_t& face) {
  const std::optional<uint16_t> colr = GetVersion(face, FontTag("COLR"));
  const bool has_bitmaps =
      HasTable(face, FontTag("CBDT")) && HasTable(face, FontTag("CBLC"));
  if (has_bitmaps || colr == 1 || HasTable(face, FontTag("sbix")) ||
      HasTable(face, FontTag("CFF2"))) {
    return FontEngine::kFontations;
  }
  // Blink asks for the version of `avar` alone in a font that is variable or
  // in colour. DirectWrite takes the colours of `COLR` 0, variable or not.
  const std::optional<uint16_t> avar = GetVersion(face, FontTag("avar"));
  const bool is_asked = HasTable(face, FontTag("fvar")) || colr == 0;
  return is_asked && avar && *avar >= 2 ? FontEngine::kFontations
                                        : FontEngine::kDirectWrite;
}

}  // namespace mitto::fonts
