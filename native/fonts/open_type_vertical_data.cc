// Copyright (C) 2012 Koji Ishii <kojiishi@gmail.com>
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/platform/fonts/opentype/open_type_vertical_data.cc

#include "mitto/fonts/open_type_vertical_data.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check_op.h"
#include "base/containers/span_reader.h"
#include "mitto/fonts/loaded_face.h"
#include "mitto/fonts/machine_face.h"

namespace mitto::fonts {

namespace {

// open_type::VheaTable, which ends with num_of_long_ver_metrics.
constexpr size_t kVheaTableSize = 36;
// open_type::VmtxTable::Entry: an advance, and a top side bearing.
constexpr size_t kVmtxEntrySize = 4;
// open_type::VORGTable up to its entries, of which Blink's has at least one,
// and an entry: a glyph, and the height of its origin.
constexpr size_t kVorgHeaderSize = 8;
constexpr size_t kVorgEntrySize = 4;

// How many advances `vmtx` has, or 0 for a font without vertical metrics.
uint16_t CountVmtxEntries(base::span<const uint8_t> vhea) {
  // Load vhea first. This table is required for fonts that support vertical
  // flow.
  if (vhea.size() < kVheaTableSize) {
    return 0;
  }
  base::SpanReader header(vhea);
  uint16_t count_vmtx_entries = 0;
  CHECK(header.Skip(kVheaTableSize - sizeof(count_vmtx_entries)) &&
        header.ReadU16BigEndian(count_vmtx_entries));
  return count_vmtx_entries;
}

}  // namespace

std::vector<uint16_t> LoadAdvanceHeights(base::span<const uint8_t> vhea,
                                         base::span<const uint8_t> vmtx,
                                         size_t glyphs) {
  const uint16_t count_vmtx_entries = CountVmtxEntries(vhea);

  // Load vmtx then. This table is required for fonts that support vertical
  // flow.
  if (vmtx.size() / kVmtxEntrySize < count_vmtx_entries) {
    return {};
  }
  base::SpanReader entries(vmtx);
  std::vector<uint16_t> advance_heights(
      std::min(size_t{count_vmtx_entries}, glyphs));
  for (uint16_t& advance_height : advance_heights) {
    CHECK(entries.ReadU16BigEndian(advance_height) &&
          entries.Skip(kVmtxEntrySize - sizeof(advance_height)));
  }
  return advance_heights;
}

std::vector<uint16_t> LoadAdvanceHeights(const FontTables& tables,
                                         size_t glyphs) {
  const auto get = [&tables](uint32_t tag) {
    const auto found = tables.find(tag);
    return found == tables.end() ? base::span<const uint8_t>()
                                 : base::span<const uint8_t>(found->second);
  };
  return LoadAdvanceHeights(get(FontTag("vhea")), get(FontTag("vmtx")), glyphs);
}

VerticalOrigins LoadVerticalOrigins(base::span<const uint8_t> vhea,
                                    base::span<const uint8_t> vorg,
                                    base::span<const uint8_t> vmtx,
                                    size_t glyphs) {
  VerticalOrigins origins;
  const uint16_t count_vmtx_entries = CountVmtxEntries(vhea);
  if (count_vmtx_entries == 0) {
    return origins;
  }

  // Load VORG. This table is optional.
  if (vorg.size() >= kVorgHeaderSize + kVorgEntrySize) {
    base::SpanReader reader(vorg);
    int16_t default_vert_origin_y = 0;
    uint16_t count_vert_origin_y_metrics = 0;
    CHECK(reader.Skip(4u) && reader.ReadI16BigEndian(default_vert_origin_y) &&
          reader.ReadU16BigEndian(count_vert_origin_y_metrics));
    if (reader.remaining() / kVorgEntrySize >= count_vert_origin_y_metrics) {
      std::vector<std::pair<Glyph, int16_t>> metrics(
          count_vert_origin_y_metrics);
      for (auto& [glyph_index, vert_origin_y] : metrics) {
        CHECK(reader.ReadU16BigEndian(glyph_index) &&
              reader.ReadI16BigEndian(vert_origin_y));
      }
      origins.default_vert_origin_y = default_vert_origin_y;
      origins.vert_origin_y =
          base::flat_map<Glyph, int16_t>(std::move(metrics));
    }
  }

  // VORG is preferred way to calculate vertical origin than vmtx,
  // so load topSideBearing from vmtx only if VORG is missing.
  if (origins.default_vert_origin_y ||
      vmtx.size() / kVmtxEntrySize < count_vmtx_entries) {
    return origins;
  }
  // After the entries, the table has only the bearings of the other glyphs.
  const size_t size_extra = vmtx.size() - kVmtxEntrySize * count_vmtx_entries;
  if (size_extra % sizeof(int16_t)) {
    return origins;
  }
  base::SpanReader reader(vmtx);
  origins.top_side_bearings.resize(
      std::min(count_vmtx_entries + size_extra / sizeof(int16_t), glyphs));
  for (size_t i = 0; i < origins.top_side_bearings.size(); ++i) {
    CHECK((i >= count_vmtx_entries || reader.Skip(sizeof(uint16_t))) &&
          reader.ReadI16BigEndian(origins.top_side_bearings[i]));
  }
  return origins;
}

OpenTypeVerticalData::OpenTypeVerticalData(const FontFace& face) : face_(face) {
  const MachineFace* const machine = face.AsMachineFace();
  if (const uint32_t vertical = machine ? machine->numbers().vertical : 0) {
    advance_heights_ =
        machine->table().Read<VerticalNumbers>(vertical).advances;
  }
}

void OpenTypeVerticalData::SetScaleAndFallbackMetrics(float size_per_unit,
                                                      float ascent,
                                                      int height) {
  size_per_unit_ = size_per_unit;
  ascent_fallback_ = ascent;
  height_fallback_ = height;
}

float OpenTypeVerticalData::AdvanceHeight(Glyph glyph) const {
  if (const LoadedFace* const loaded = face_->AsLoadedFace()) {
    return AdvanceHeightInFile(loaded->advance_heights(), glyph);
  }
  if (advance_heights_.length != 0) {
    // The numbers have no advance for the missing glyph and for those that
    // only another feature than `vert` draws, which take the face's height, as
    // a face without `vmtx` does.
    if (const std::optional<uint32_t> advance_f_unit =
            face_->AsMachineFace()->table().FindInSegments(advance_heights_,
                                                           glyph)) {
      float advance = *advance_f_unit * size_per_unit_;
      return advance;
    }
  }

  // No vertical info in the font file; use height as advance.
  return height_fallback_;
}

float OpenTypeVerticalData::AdvanceHeightInFile(
    base::span<const uint16_t> heights,
    uint32_t glyph) const {
  if (!heights.empty()) {
    uint16_t advance_f_unit =
        heights[std::min(size_t{glyph}, heights.size() - 1)];
    float advance = advance_f_unit * size_per_unit_;
    return advance;
  }

  // No vertical info in the font file; use height as advance.
  return height_fallback_;
}

void OpenTypeVerticalData::GetVerticalTranslationsForGlyphs(
    float size,
    SyntheticStyle style,
    base::span<const Glyph> glyphs,
    base::span<float> out_xy_array) const {
  CHECK_EQ(out_xy_array.size(), glyphs.size() * 2);
  const LoadedFace* const loaded = face_->AsLoadedFace();
  for (size_t i = 0; i < glyphs.size(); ++i) {
    float width = face_->GetAdvance(glyphs[i]) * size_per_unit_;
    out_xy_array[i * 2] = -width / 2;

    // No vertical info in the font file; use ascent as vertical origin.
    out_xy_array[i * 2 + 1] =
        loaded ? GetVerticalTranslationInFile(*loaded, size, style, glyphs[i])
               : -ascent_fallback_;
  }
}

float OpenTypeVerticalData::GetVerticalTranslationInFile(const LoadedFace& face,
                                                         float size,
                                                         SyntheticStyle style,
                                                         Glyph glyph) const {
  const VerticalOrigins& origins = face.vertical_origins();

  // For Y, try VORG first.
  if (origins.default_vert_origin_y) {
    int16_t vert_origin_yf_unit = *origins.default_vert_origin_y;
    if (const auto it = origins.vert_origin_y.find(glyph);
        glyph != kMissingGlyph && it != origins.vert_origin_y.end()) {
      vert_origin_yf_unit = it->second;
    }
    return -vert_origin_yf_unit * size_per_unit_;
  }

  // If no VORG, try vmtx next.
  if (!origins.top_side_bearings.empty()) {
    const int16_t top_side_bearing_f_unit = origins.top_side_bearings[std::min(
        size_t{glyph}, origins.top_side_bearings.size() - 1)];
    const float top_side_bearing = top_side_bearing_f_unit * size_per_unit_;
    // What only `COLR` 1 draws hangs from the ascent, as nothing here says
    // where it is.
    if (const std::optional<GlyphBounds> bounds =
            face.MeasureBounds(glyph, size, style)) {
      return bounds->top - top_side_bearing;
    }
  }

  // No vertical info in the font file; use ascent as vertical origin.
  return -ascent_fallback_;
}

}  // namespace mitto::fonts
