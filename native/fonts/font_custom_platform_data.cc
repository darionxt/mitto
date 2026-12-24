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
#include <hb.h>
// clang-format on
#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>
#include <vector>

#include "mitto/fonts/font_description.h"
#include "mitto/fonts/font_table.h"

namespace mitto::fonts {

namespace {

constexpr hb_tag_t kWeightTag = HB_TAG('w', 'g', 'h', 't');
constexpr hb_tag_t kWidthTag = HB_TAG('w', 'd', 't', 'h');
constexpr hb_tag_t kOpticalSizeTag = HB_TAG('o', 'p', 's', 'z');

// An axis, and where on it the font is to be.
struct Axis {
  // As Skia does, to the nearest place that the axis has.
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

// The style's `requested` weight or width within what the face's descriptor
// says, or within the axis if that is `auto`.
void SetFromStyle(FontSelectionValue requested,
                  const FontSelectionRange& capability,
                  Axis& axis) {
  const FontSelectionRange range = axis.Range();
  axis.Set((capability.is_set_from_auto && range.IsValid() ? range : capability)
               .ClampToRange(requested)
               .value());
}

// Puts the axes where Blink puts them for a style. No font of Windows' has an
// axis for its slant.
void SetAxes(const FontDescription& description,
             const FontSelectionCapabilities& capabilities,
             std::vector<Axis>& axes) {
  const FontSelectionRequest request = description.GetFontSelectionRequest();
  for (Axis& axis : axes) {
    switch (axis.tag) {
      case kWeightTag:
        SetFromStyle(request.weight, capabilities.weight, axis);
        break;
      case kWidthTag:
        SetFromStyle(request.width, capabilities.width, axis);
        break;
      case kOpticalSizeTag:
        // Text of no size leaves the axis alone, as its adjusted size is 0 / 0.
        if (description.optical_sizing && description.computed_size != 0) {
          axis.Set(description.AdjustedSpecifiedSize());
        }
        break;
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
scoped_refptr<const FontFace> FindInstance(
    const scoped_refptr<const FontFace>& face,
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
    scoped_refptr<const FontFace> face,
    bool is_bold,
    bool is_italic)
    : face_(std::move(face)), is_bold_(is_bold), is_italic_(is_italic) {}

FontCustomPlatformData::~FontCustomPlatformData() = default;

scoped_refptr<const SimpleFontData> FontCustomPlatformData::GetFontData(
    const FontDescription& description,
    const FontSelectionCapabilities& capabilities,
    scoped_refptr<const CustomFontData> custom_font_data) const {
  scoped_refptr<const FontFace> face = face_;
  bool synthetic_bold =
      description.is_synthetic_bold && description.synthetic_bold_allowed;
  if (const uint32_t offset = face_->numbers().variation) {
    const auto variation = face_->table().Read<VariationNumbers>(offset);
    std::vector<Axis> axes = ReadAxes(face_->table(), variation);
    if (capabilities.weight.is_set_from_auto) {
      // An axis that goes beyond the normal weight makes the font bold itself.
      const auto weight = std::ranges::find(axes, kWeightTag, &Axis::tag);
      if (weight != axes.end() && weight->Range().IsValid()) {
        synthetic_bold &= weight->maximum <= kNormalWeightValue &&
                          description.weight >= kBoldThreshold;
      }
    }
    SetAxes(description, capabilities, axes);
    face = FindInstance(face_, variation, axes);
  }
  const FontKey key{.face = face->index(),
                    .size = description.EffectiveFontSize(),
                    .synthetic_bold = synthetic_bold && !is_bold_,
                    .synthetic_italic = description.is_synthetic_italic &&
                                        description.synthetic_italic_allowed &&
                                        !is_italic_,
                    .orientation = description.orientation};
  return base::MakeRefCounted<SimpleFontData>(std::move(face), key,
                                              /*subpixel_ascent_descent=*/false,
                                              std::move(custom_font_data));
}

}  // namespace mitto::fonts
