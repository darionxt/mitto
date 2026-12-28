// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// The layers of a background or of a mask, each with an image and where that
// goes: https://drafts.csswg.org/css-backgrounds/#layering
//
// Upstream: third_party/blink/renderer/core/style/fill_layer.h

#ifndef MITTO_STYLE_FILL_LAYERS_H_
#define MITTO_STYLE_FILL_LAYERS_H_

#include <stdint.h>

#include <vector>

#include "base/containers/enum_set.h"
#include "base/containers/span.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"
#include "mitto/style/style_image.h"

namespace mitto {

class CssValue;
class StyleResolverState;

// Blink has enums for the keywords, which only its painting tells from them.
struct FillLayer {
  // With the names that css_properties.json5 has.
  enum class Property : uint8_t {
    kAttachment,
    kBlendMode,
    kClip,
    kCompositingOperator,
    kImage,
    kMaskMode,
    kOrigin,
    kPositionX,
    kPositionY,
    kRepeat,
    kSize,
    kMinValue = kAttachment,
    kMaxValue = kSize,
  };
  using Properties =
      base::EnumSet<Property, Property::kMinValue, Property::kMaxValue>;

  // An offset from the left or the top, unless `edge` is another side.
  struct Position {
    bool operator==(const Position& other) const = default;

    Length offset = Length::Percent(0);
    bool is_from_far_edge = false;
    // Whether the value names an edge.
    bool has_edge = false;
  };

  struct Repeat {
    bool operator==(const Repeat& other) const = default;

    CssValueId x = CssValueId::kRepeat;
    CssValueId y = CssValueId::kRepeat;
  };

  struct Size {
    bool operator==(const Size& other) const = default;

    // contain, cover, or kInvalid for `lengths`.
    CssValueId keyword = CssValueId::kInvalid;
    LengthSize lengths;
  };

  explicit FillLayer(CssValueId initial_origin);
  FillLayer(const FillLayer&);
  FillLayer(FillLayer&&);
  FillLayer& operator=(const FillLayer&);
  FillLayer& operator=(FillLayer&&);
  ~FillLayer();

  bool operator==(const FillLayer& other) const;

  // What a value gives, and not the repetition of those of other layers.
  Properties set_properties;

  // Null for none.
  scoped_refptr<const StyleImage> image;
  Position position_x;
  Position position_y;
  Size size;
  Repeat repeat;
  CssValueId attachment = CssValueId::kScroll;
  // `border-area text` counts as kBorderArea with this set.
  CssValueId clip = CssValueId::kBorderBox;
  bool clips_to_text_too = false;
  CssValueId origin;
  CssValueId blend_mode = CssValueId::kNormal;
  CssValueId mask_mode = CssValueId::kMatchSource;
  CssValueId compositing_operator = CssValueId::kAdd;
};

class FillLayers {
 public:
  enum class Type : uint8_t { kBackground, kMask };

  // One layer, with the initial value of everything.
  explicit FillLayers(Type type);
  FillLayers(const FillLayers&);
  FillLayers(FillLayers&&);
  FillLayers& operator=(const FillLayers&);
  FillLayers& operator=(FillLayers&&);
  ~FillLayers();

  bool operator==(const FillLayers& other) const = default;

  // From the one on top. There is one at least.
  const std::vector<FillLayer>& Layers() const { return layers_; }
  base::span<FillLayer> MutableLayers() { return layers_; }

  void SetInitial(FillLayer::Property property);
  // Leaves no layer an image.
  void ClearImages();
  void Inherit(FillLayer::Property property, const FillLayers& parent);
  // `value` is one, or a list with one for each layer.
  void SetValue(FillLayer::Property property,
                StyleResolverState& state,
                const CssValue& value);

  // Drops the layers that have no image of their own, and repeats the values of
  // each property for the layers that have none.
  void Adjust();

  // Whether the image of some layer is a url().
  bool HasUrlImage() const;
  // Whether some layer has an image.
  bool HasImage() const;

 private:
  static FillLayer InitialLayer(Type type);

  Type type_;
  std::vector<FillLayer> layers_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_FILL_LAYERS_H_
