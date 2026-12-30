// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011-2012. All rights reserved.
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
// The box of a replaced element, whose content is not laid out with the page:
// an image, a canvas, a frame, a video, a plugin, or the root of an SVG image.
// What has a natural size has a class of its own.
//
// Upstream: third_party/blink/renderer/core/layout/layout_replaced.h
// Upstream: third_party/blink/renderer/core/layout/layout_replaced.cc

#ifndef MITTO_LAYOUT_LAYOUT_REPLACED_H_
#define MITTO_LAYOUT_LAYOUT_REPLACED_H_

#include <optional>

#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/natural_sizing_info.h"

namespace mitto {

class LayoutReplaced : public LayoutBox {
 public:
  // The size of a content that has none of its own.
  static constexpr int kDefaultWidth = 300;
  static constexpr int kDefaultHeight = 150;

  explicit LayoutReplaced(Node* node);

  const char* GetName() const override;

  bool RespectsCSSOverflow() const override;

  // The size that the content has, in layout's units, where the style has no
  // say. This class gives a size of zero.
  virtual PhysicalNaturalSizingInfo GetNaturalDimensions() const;
  // The same with an `object-view-box` applied.
  PhysicalNaturalSizingInfo ComputeNaturalSizingInfo() const;

  // Where `object-fit` and `object-position` put all of the content, in the
  // coordinates of the box, which cuts it where ClipsToContentBox().
  PhysicalRect ReplacedContentRect() const;
  bool ClipsToContentBox() const;

 protected:
  virtual bool ShouldApplyObjectViewBox() const;

 private:
  // The part of the content that `object-view-box` names, or nullopt where it
  // changes nothing: a shape without an area and one around the whole content
  // don't, and neither does any for a content that lacks a size.
  std::optional<PhysicalRect> ComputeObjectViewBoxRect(
      const PhysicalNaturalSizingInfo& sizing_info) const;
  PhysicalRect ComputeObjectFitAndPositionRect(
      const PhysicalRect& base_content_rect,
      const PhysicalNaturalSizingInfo& sizing_info) const;
};

template <>
struct DowncastTraits<LayoutReplaced> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutReplaced();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_REPLACED_H_
