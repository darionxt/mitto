// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/build/scripts/core/css/properties/templates/style_builder_functions.tmpl
// Upstream: third_party/blink/renderer/core/css/resolver/css_to_style_map.cc
// Upstream: third_party/blink/renderer/core/style/fill_layer.cc

#include "mitto/style/fill_layers.h"

#include <stddef.h>

#include <algorithm>

#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_repeat_style_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"

namespace mitto {

namespace {

using Property = FillLayer::Property;

CssValueId KeywordOf(const CssValue& value) {
  return To<CssIdentifierValue>(value).value_id();
}

// The keywords with a name of their own in the prefixed properties.
CssValueId BoxOf(const CssValue& value) {
  switch (const CssValueId keyword = KeywordOf(value)) {
    case CssValueId::kBorder:
      return CssValueId::kBorderBox;
    case CssValueId::kPadding:
      return CssValueId::kPaddingBox;
    case CssValueId::kContent:
      return CssValueId::kContentBox;
    default:
      return keyword;
  }
}

void CopyProperty(Property property, const FillLayer& from, FillLayer& to) {
  switch (property) {
    case Property::kAttachment:
      to.attachment = from.attachment;
      return;
    case Property::kBlendMode:
      to.blend_mode = from.blend_mode;
      return;
    case Property::kClip:
      to.clip = from.clip;
      to.clips_to_text_too = from.clips_to_text_too;
      return;
    case Property::kCompositingOperator:
      to.compositing_operator = from.compositing_operator;
      return;
    case Property::kImage:
      to.image = from.image;
      return;
    case Property::kMaskMode:
      to.mask_mode = from.mask_mode;
      return;
    case Property::kOrigin:
      to.origin = from.origin;
      return;
    case Property::kPositionX:
      to.position_x = from.position_x;
      return;
    case Property::kPositionY:
      to.position_y = from.position_y;
      return;
    case Property::kRepeat:
      to.repeat = from.repeat;
      return;
    case Property::kSize:
      to.size = from.size;
      return;
  }
  NOTREACHED();
}

FillLayer::Position ConvertPosition(StyleResolverState& state,
                                    const CssValue& value) {
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    const CssValueId edge = KeywordOf(pair->First());
    return {
        .offset = style_builder_converter::ConvertLength(state, pair->Second()),
        .is_from_far_edge =
            edge == CssValueId::kRight || edge == CssValueId::kBottom,
        .has_edge = true};
  }
  return {.offset =
              style_builder_converter::ConvertPositionLength(state, value)};
}

FillLayer::Size ConvertSize(StyleResolverState& state, const CssValue& value) {
  using style_builder_converter::ConvertLengthOrAuto;
  if (const auto* const keyword = DynamicTo<CssIdentifierValue>(&value);
      keyword && keyword->value_id() != CssValueId::kAuto) {
    return {.keyword = keyword->value_id(), .lengths = LengthSize()};
  }
  if (const auto* const pair = DynamicTo<CssValuePair>(&value)) {
    return {.lengths = LengthSize(ConvertLengthOrAuto(state, pair->First()),
                                  ConvertLengthOrAuto(state, pair->Second()))};
  }
  return {.lengths =
              LengthSize(ConvertLengthOrAuto(state, value), Length::Auto())};
}

// CSSToStyleMap's functions, of which each sets a property.
void SetProperty(Property property,
                 StyleResolverState& state,
                 const CssValue& value,
                 const FillLayer& initial_layer,
                 FillLayer& layer) {
  // Which a shorthand gives a layer that does not say this part.
  if (value.IsCssWideKeyword()) {
    CopyProperty(property, initial_layer, layer);
    return;
  }
  switch (property) {
    case Property::kAttachment:
      layer.attachment = KeywordOf(value);
      return;
    case Property::kBlendMode:
      layer.blend_mode = KeywordOf(value);
      return;
    case Property::kClip:
      layer.clips_to_text_too = CssValuePair::Is(value);
      layer.clip =
          layer.clips_to_text_too ? CssValueId::kBorderArea : BoxOf(value);
      return;
    case Property::kCompositingOperator:
      layer.compositing_operator = KeywordOf(value);
      return;
    case Property::kImage:
      layer.image = StyleImage::Create(state, value);
      return;
    case Property::kMaskMode:
      layer.mask_mode = KeywordOf(value);
      return;
    case Property::kOrigin:
      layer.origin = BoxOf(value);
      return;
    case Property::kPositionX:
      layer.position_x = ConvertPosition(state, value);
      return;
    case Property::kPositionY:
      layer.position_y = ConvertPosition(state, value);
      return;
    case Property::kRepeat: {
      const auto& repeat = To<CssRepeatStyleValue>(value);
      layer.repeat = {.x = repeat.X(), .y = repeat.Y()};
      return;
    }
    case Property::kSize:
      layer.size = ConvertSize(state, value);
      return;
  }
  NOTREACHED();
}

void RepeatEdge(const FillLayer::Position& from, FillLayer::Position& to) {
  if (from.has_edge) {
    to.is_from_far_edge = from.is_from_far_edge;
  }
}

// FillLayer::FillUnsetProperties(): a property's values again, in their order,
// for the layers without one.
void RepeatValues(Property property, std::vector<FillLayer>& layers) {
  const size_t count = static_cast<size_t>(
      std::ranges::find_if_not(layers,
                               [&](const FillLayer& layer) {
                                 return layer.set_properties.Has(property);
                               }) -
      layers.begin());
  if (count == 0) {
    return;
  }
  size_t next_pattern = 0;
  for (size_t i = count; i < layers.size(); ++i) {
    const FillLayer& pattern = layers[next_pattern];
    FillLayer& layer = layers[i];
    // As in Blink, which counts on from a layer that has the pattern's values
    // again, but starts over at the first such layer. The edges below tell.
    ++next_pattern;
    if (next_pattern == i) {
      next_pattern = 0;
    }
    if (property == Property::kPositionX || property == Property::kPositionY) {
      if (property == Property::kPositionX) {
        layer.position_x.offset = pattern.position_x.offset;
      } else {
        layer.position_y.offset = pattern.position_y.offset;
      }
      // As Blink has it, each of the two copies the edges of both, and no copy
      // says that its edge has a name.
      RepeatEdge(pattern.position_x, layer.position_x);
      RepeatEdge(pattern.position_y, layer.position_y);
    } else {
      CopyProperty(property, pattern, layer);
    }
  }
}

}  // namespace

FillLayer::FillLayer(CssValueId initial_origin) : origin(initial_origin) {}

FillLayer::FillLayer(const FillLayer&) = default;
FillLayer::FillLayer(FillLayer&&) = default;
FillLayer& FillLayer::operator=(const FillLayer&) = default;
FillLayer& FillLayer::operator=(FillLayer&&) = default;
FillLayer::~FillLayer() = default;

bool FillLayer::operator==(const FillLayer& other) const {
  return set_properties == other.set_properties &&
         base::ValuesEquivalent(image, other.image) &&
         position_x == other.position_x && position_y == other.position_y &&
         size == other.size && repeat == other.repeat &&
         attachment == other.attachment && clip == other.clip &&
         clips_to_text_too == other.clips_to_text_too &&
         origin == other.origin && blend_mode == other.blend_mode &&
         mask_mode == other.mask_mode &&
         compositing_operator == other.compositing_operator;
}

FillLayers::FillLayers(Type type) : type_(type), layers_({InitialLayer(type)}) {
  layers_.front().set_properties = FillLayer::Properties::All();
}

FillLayers::FillLayers(const FillLayers&) = default;
FillLayers::FillLayers(FillLayers&&) = default;
FillLayers& FillLayers::operator=(const FillLayers&) = default;
FillLayers& FillLayers::operator=(FillLayers&&) = default;
FillLayers::~FillLayers() = default;

void FillLayers::SetInitial(Property property) {
  CopyProperty(property, InitialLayer(type_), layers_.front());
  layers_.front().set_properties.Put(property);
  for (size_t i = 1; i < layers_.size(); ++i) {
    layers_[i].set_properties.Remove(property);
  }
}

void FillLayers::ClearImages() {
  SetInitial(Property::kImage);
  for (FillLayer& layer : layers_) {
    layer.image = nullptr;
  }
}

void FillLayers::Inherit(Property property, const FillLayers& parent) {
  size_t count = 0;
  for (const FillLayer& layer : parent.layers_) {
    if (!layer.set_properties.Has(property)) {
      break;
    }
    if (count == layers_.size()) {
      layers_.push_back(InitialLayer(type_));
    }
    CopyProperty(property, layer, layers_[count]);
    layers_[count].set_properties.Put(property);
    ++count;
  }
  for (size_t i = count; i < layers_.size(); ++i) {
    layers_[i].set_properties.Remove(property);
  }
}

void FillLayers::SetValue(Property property,
                          StyleResolverState& state,
                          const CssValue& value) {
  const FillLayer initial_layer = InitialLayer(type_);
  size_t count = 0;
  const auto set_next = [&](const CssValue& layer_value) {
    if (count == layers_.size()) {
      layers_.push_back(initial_layer);
    }
    SetProperty(property, state, layer_value, initial_layer, layers_[count]);
    layers_[count].set_properties.Put(property);
    ++count;
  };
  // As Blink has it, background-clip alone sets every layer there is.
  const bool repeats =
      property == Property::kClip && type_ == Type::kBackground;
  do {
    if (const auto* const list = DynamicTo<CssValueList>(&value)) {
      for (const scoped_refptr<const CssValue>& item : *list) {
        set_next(*item);
      }
    } else {
      set_next(value);
    }
  } while (repeats && count < layers_.size());
  for (size_t i = count; i < layers_.size(); ++i) {
    layers_[i].set_properties.Remove(property);
  }
}

// FillLayer::CullUnusedLayers() and FillUnsetProperties().
void FillLayers::Adjust() {
  if (layers_.size() == 1) {
    return;
  }
  layers_.erase(std::ranges::find_if_not(layers_.begin() + 1, layers_.end(),
                                         [](const FillLayer& layer) {
                                           return layer.set_properties.Has(
                                               Property::kImage);
                                         }),
                layers_.end());
  for (const Property property : FillLayer::Properties::All()) {
    // A layer without an image has `none`.
    if (property != Property::kImage) {
      RepeatValues(property, layers_);
    }
  }
}

bool FillLayers::HasUrlImage() const {
  return std::ranges::any_of(layers_, [](const FillLayer& layer) {
    return layer.image && layer.image->MayContainUrl();
  });
}

bool FillLayers::HasImage() const {
  return std::ranges::any_of(
      layers_, [](const FillLayer& layer) { return !!layer.image; });
}

// static
FillLayer FillLayers::InitialLayer(Type type) {
  FillLayer layer(type == Type::kBackground ? CssValueId::kPaddingBox
                                            : CssValueId::kBorderBox);
  if (type == Type::kMask) {
    // As Blink has it, a layer of a mask never repeats what another has.
    layer.set_properties.Put(Property::kCompositingOperator);
  }
  return layer;
}

}  // namespace mitto
