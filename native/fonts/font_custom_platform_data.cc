// Copyright (C) 2007 Apple Computer, Inc.
// Copyright (c) 2007, 2008, 2009, Google Inc. All rights reserved.
// Copyright (C) 2010 Company 100, Inc.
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
// Upstream: third_party/blink/renderer/platform/fonts/font_custom_platform_data.cc

#include "mitto/fonts/font_custom_platform_data.h"

// clang-format off
#include <hb-ot.h>
#include <hb.h>
// clang-format on
#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_table.h"

namespace mitto::fonts {

namespace {

constexpr hb_tag_t kWeightTag = HB_TAG('w', 'g', 'h', 't');
constexpr hb_tag_t kWidthTag = HB_TAG('w', 'd', 't', 'h');
constexpr hb_tag_t kItalicTag = HB_TAG('i', 't', 'a', 'l');
constexpr hb_tag_t kSlantTag = HB_TAG('s', 'l', 'n', 't');
constexpr hb_tag_t kOpticalSizeTag = HB_TAG('o', 'p', 's', 'z');

// So many `font-variation-settings` are none.
constexpr size_t kMaxSettings = std::numeric_limits<uint16_t>::max();

// How many places on its axes a loaded font is kept for.
constexpr size_t kMaxPlaces = 16;

// An axis, and where on it the font is to be.
struct Axis {
  // As the engines do, to the nearest place that the axis has.
  void Set(float wanted) { value = std::clamp(wanted, minimum, maximum); }

  // What the axis has, in the values of a style.
  FontSelectionRange Range() const {
    return {.minimum = FontSelectionValue(minimum),
            .maximum = FontSelectionValue(maximum)};
  }

  hb_tag_t tag;
  float minimum;
  // Where the font's file has the axis without any instance's coordinates.
  float initial;
  float maximum;
  float value;
};

// The axes of a loaded font, of which HarfBuzz puts the three numbers in order.
std::vector<Axis> ReadAxes(hb_face_t* file) {
  std::vector<hb_ot_var_axis_info_t> infos(hb_ot_var_get_axis_count(file));
  auto count = static_cast<unsigned int>(infos.size());
  hb_ot_var_get_axis_infos(file, /*start_offset=*/0, &count, infos.data());
  std::vector<Axis> axes;
  for (const hb_ot_var_axis_info_t& info : infos) {
    axes.push_back({.tag = info.tag,
                    .minimum = info.min_value,
                    .initial = info.default_value,
                    .maximum = info.max_value,
                    .value = info.default_value});
  }
  return axes;
}

std::vector<Axis> ReadAxes(const FontTable& table,
                           const VariationNumbers& variation) {
  std::vector<Axis> axes;
  for (uint32_t i = 0; i < variation.axes.length; ++i) {
    const auto numbers = table.At<AxisNumbers>(variation.axes, i);
    const float initial = static_cast<float>(numbers.initial) / kFixedOne;
    axes.push_back({.tag = numbers.tag,
                    .minimum = static_cast<float>(numbers.min) / kFixedOne,
                    .initial = initial,
                    .maximum = static_cast<float>(numbers.max) / kFixedOne,
                    .value = initial});
  }
  return axes;
}

// Whether a style takes the axis' own range, as the face's descriptor is
// `auto`.
bool IsFromAxis(const FontSelectionRange& capability, const Axis& axis) {
  return capability.is_set_from_auto && axis.Range().IsValid();
}

// The style's `requested` weight or width within what the face's descriptor
// says, or within the axis if that is `auto`.
void SetFromStyle(FontSelectionValue requested,
                  const FontSelectionRange& capability,
                  Axis& axis) {
  axis.Set((IsFromAxis(capability, axis) ? axis.Range() : capability)
               .ClampToRange(requested)
               .value());
}

const Axis* FindAxis(const std::vector<Axis>& axes, hb_tag_t tag) {
  const auto found = std::ranges::find(axes, tag, &Axis::tag);
  return found == axes.end() ? nullptr : &*found;
}

// Whether the font's own axis makes the style italic. The keyword `italic`
// alone asks for that, and no angle does.
bool UsesItalicAxis(const FontDescription& description,
                    const std::vector<Axis>& axes) {
  const Axis* const italic = FindAxis(axes, kItalicTag);
  return description.is_italic_keyword && italic && italic->minimum <= 1 &&
         italic->maximum >= 1;
}

// Puts the axes where Blink puts them for a style.
void SetAxes(const FontDescription& description,
             const FontSelectionCapabilities& capabilities,
             std::vector<Axis>& axes) {
  const FontSelectionRequest request = description.GetFontSelectionRequest();
  const bool uses_italic_axis = UsesItalicAxis(description, axes);
  for (Axis& axis : axes) {
    switch (axis.tag) {
      case kWeightTag:
        SetFromStyle(request.weight, capabilities.weight, axis);
        break;
      case kWidthTag:
        SetFromStyle(request.width, capabilities.width, axis);
        break;
      case kItalicTag:
        axis.Set(uses_italic_axis ? 1 : 0);
        break;
      case kSlantTag:
        // CSS and OpenType have opposite definitions of direction of slant
        // angle. In OpenType positive values turn counter-clockwise, negative
        // values clockwise - in CSS positive values are clockwise rotations /
        // skew.
        if (uses_italic_axis) {
          axis.Set(axis.initial);
        } else if (IsFromAxis(capabilities.slope, axis)) {
          axis.Set(axis.Range().ClampToRange(-request.slope).value());
        } else {
          axis.Set(-capabilities.slope.ClampToRange(request.slope).value());
        }
        break;
      case kOpticalSizeTag:
        // Text of no size leaves the axis alone, as its adjusted size is 0 / 0.
        if (description.optical_sizing && description.computed_size != 0) {
          axis.Set(description.AdjustedSpecifiedSize());
        }
        break;
    }
    if (description.variation_settings.size() >= kMaxSettings) {
      continue;
    }
    for (const FontSetting<float>& setting : description.variation_settings) {
      if (hb_tag_from_string(setting.tag.data(),
                             static_cast<int>(setting.tag.size())) ==
          axis.tag) {
        axis.Set(setting.value);
      }
    }
  }
}

// How far `place`, which has a number for each axis, is from where the axes are
// to be. The width counts first, as it changes the advances most, then the
// weight.
std::array<float, 3> DistanceOf(const std::vector<Axis>& axes,
                                const std::vector<float>& place) {
  std::array<float, 3> distance = {};
  for (size_t i = 0; i < axes.size(); ++i) {
    const float from_axis = fabsf(axes[i].value - place[i]);
    switch (axes[i].tag) {
      case kWidthTag:
        distance[0] = from_axis;
        break;
      case kWeightTag:
        distance[1] = from_axis;
        break;
      case kOpticalSizeTag:
        distance[2] = from_axis;
        break;
    }
  }
  return distance;
}

// The face with the numbers for where the axes are: `face` itself, or the named
// instance that is nearer than it.
scoped_refptr<const MachineFace> FindInstance(
    const scoped_refptr<const MachineFace>& face,
    const VariationNumbers& variation,
    const std::vector<Axis>& axes) {
  std::vector<float> place;
  for (const Axis& axis : axes) {
    place.push_back(axis.initial);
  }
  std::array<float, 3> shortest = DistanceOf(axes, place);
  std::optional<uint32_t> nearest;
  for (uint32_t i = 0; i < variation.instances.length; ++i) {
    for (uint32_t axis = 0; axis < axes.size(); ++axis) {
      place[axis] = face->table().Coordinate(variation, i, axis);
    }
    const std::array<float, 3> distance = DistanceOf(axes, place);
    if (distance < shortest) {
      shortest = distance;
      nearest = i;
    }
  }
  return nearest ? face->GetInstance(*nearest) : face;
}

}  // namespace

FontCustomPlatformData::FontCustomPlatformData(
    scoped_refptr<const MachineFace> face,
    bool is_bold,
    bool is_italic)
    : machine_face_(std::move(face)),
      is_bold_(is_bold),
      is_italic_(is_italic),
      loaded_faces_(kMaxPlaces) {}

FontCustomPlatformData::FontCustomPlatformData(PassKey,
                                               hb::unique_ptr<hb_face_t> file,
                                               size_t data_size)
    : file_(std::move(file)),
      data_size_(data_size),
      loaded_faces_(kMaxPlaces) {}

FontCustomPlatformData::~FontCustomPlatformData() = default;

// static
scoped_refptr<const FontCustomPlatformData> FontCustomPlatformData::Create(
    scoped_refptr<const base::RefCountedMemory> sfnt) {
  const base::span<const char> bytes = base::as_chars(base::span(*sfnt));
  // The bytes stay for as long as HarfBuzz reads them, which every face of the
  // font has it do.
  using Owner = scoped_refptr<const base::RefCountedMemory>;
  const hb::unique_ptr<hb_blob_t> blob(hb_blob_create(
      bytes.data(), base::checked_cast<unsigned int>(bytes.size()),
      HB_MEMORY_MODE_READONLY, new Owner(std::move(sfnt)),
      [](void* owner) { delete static_cast<Owner*>(owner); }));
  hb::unique_ptr<hb_face_t> file(hb_face_create(blob.get(), /*index=*/0));
  hb_face_make_immutable(file.get());
  auto made = base::MakeRefCounted<FontCustomPlatformData>(
      PassKey(), std::move(file), bytes.size());
  return made->GetLoadedFace({}) ? made : nullptr;
}

scoped_refptr<const SimpleFontData> FontCustomPlatformData::GetFontData(
    const FontDescription& description,
    const FontSelectionCapabilities& capabilities,
    scoped_refptr<const CustomFontData> custom_font_data) const {
  std::vector<Axis> axes;
  VariationNumbers variation;
  if (file_) {
    axes = ReadAxes(file_.get());
  } else if (const uint32_t offset = machine_face_->numbers().variation) {
    variation = machine_face_->table().Read<VariationNumbers>(offset);
    axes = ReadAxes(machine_face_->table(), variation);
  }

  bool synthetic_bold =
      description.is_synthetic_bold && description.synthetic_bold_allowed;
  bool synthetic_italic =
      description.is_synthetic_italic && description.synthetic_italic_allowed;
  // An axis that goes beyond the normal style makes the font bold or slanted
  // itself.
  if (const Axis* const weight = FindAxis(axes, kWeightTag);
      weight && IsFromAxis(capabilities.weight, *weight)) {
    synthetic_bold &= weight->Range().maximum.value() <= kNormalWeightValue &&
                      description.weight >= kBoldThreshold;
  }
  if (UsesItalicAxis(description, axes)) {
    synthetic_italic = false;
  } else if (const Axis* const slant = FindAxis(axes, kSlantTag);
             slant && IsFromAxis(capabilities.slope, *slant)) {
    synthetic_italic &= slant->Range().minimum.value() >= kNormalSlopeValue &&
                        description.style >= kItalicSlopeValue;
  }

  SetAxes(description, capabilities, axes);
  scoped_refptr<const FontFace> face = machine_face_;
  if (file_) {
    std::vector<float> place;
    for (const Axis& axis : axes) {
      place.push_back(axis.value);
    }
    face = GetLoadedFace(place);
  } else if (!axes.empty()) {
    face = FindInstance(machine_face_, variation, axes);
  }
  const FontKey key{
      .face = face->index(),
      .size = description.EffectiveFontSize(),
      .synthetic_bold = synthetic_bold && !is_bold_,
      .synthetic_italic = synthetic_italic && !is_italic_,
      .orientation = description.orientation,
      .feature_settings = description.descriptor_feature_settings};
  return base::MakeRefCounted<SimpleFontData>(std::move(face), key,
                                              /*subpixel_ascent_descent=*/false,
                                              std::move(custom_font_data));
}

scoped_refptr<const LoadedFace> FontCustomPlatformData::GetLoadedFace(
    const std::vector<float>& place) const {
  if (const auto found = loaded_faces_.Get(place);
      found != loaded_faces_.end()) {
    return found->second;
  }
  scoped_refptr<const LoadedFace> made = LoadedFace::Create(*file_, place);
  loaded_faces_.Put(place, made);
  return made;
}

}  // namespace mitto::fonts
