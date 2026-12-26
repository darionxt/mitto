// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/layout/svg/svg_character_data.h

#ifndef MITTO_LAYOUT_SVG_SVG_CHARACTER_DATA_H_
#define MITTO_LAYOUT_SVG_SVG_CHARACTER_DATA_H_

#include <stdint.h>

#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace mitto {

// What the attributes x, y, dx, dy and rotate say of one character of a <text>.
struct SvgCharacterData {
  static constexpr float EmptyValue() {
    return std::numeric_limits<float>::quiet_NaN();
  }
  static bool IsEmptyValue(float value) { return std::isnan(value); }

  bool HasX() const { return !IsEmptyValue(x); }
  bool HasY() const { return !IsEmptyValue(y); }
  bool HasDx() const { return !IsEmptyValue(dx); }
  bool HasDy() const { return !IsEmptyValue(dy); }
  bool HasRotate() const { return !IsEmptyValue(rotate); }

  float x = EmptyValue();
  float y = EmptyValue();
  float dx = EmptyValue();
  float dy = EmptyValue();
  float rotate = EmptyValue();
  // Whether `text-anchor` starts again at the character.
  bool anchored_chunk = false;
};

// The characters that the attributes say something of, each with its index
// among the addressable characters of the <text>, in their order.
using SvgCharacterDataList = std::vector<std::pair<uint32_t, SvgCharacterData>>;

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_CHARACTER_DATA_H_
