// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/list/layout_list_marker_image.cc

#include "mitto/layout/list/layout_list_marker_image.h"

#include "mitto/dom/box_tree.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/font_height.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/layout_image_resource.h"
#include "mitto/layout/layout_view.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_font.h"

namespace mitto {

LayoutListMarkerImage::LayoutListMarkerImage(Document& document)
    : LayoutImage(nullptr) {
  SetDocumentForAnonymous(document);
}

const char* LayoutListMarkerImage::GetName() const {
  return "LayoutListMarkerImage";
}

void LayoutListMarkerImage::GeneratedImageFailed(bool is_at_once) {
  // If error occurred, image marker should be replaced by a LayoutText.
  View()->GetBoxTree()->StyleImageFailed();
}

PhysicalSize LayoutListMarkerImage::DefaultSize() const {
  const LayoutUnit bullet_width = Style()
                                      .GetFont()
                                      ->GetFont()
                                      .PrimaryFont()
                                      .metrics()
                                      .GetFontHeight()
                                      .ascent /
                                  2;
  return PhysicalSize(bullet_width, bullet_width);
}

PhysicalNaturalSizingInfo LayoutListMarkerImage::GetNaturalDimensions() const {
  PhysicalNaturalSizingInfo sizing_info = LayoutImage::GetNaturalDimensions();

  // If this is an image without natural width and height, compute the concrete
  // object size by using a default object size of (ascent/2 x ascent/2).
  if (sizing_info.size.IsEmpty()) {
    const auto natural_dimensions = PhysicalNaturalSizingInfo::FromSizingInfo(
        ImageResource()->GetNaturalDimensions(Style().EffectiveZoom()));
    sizing_info = PhysicalNaturalSizingInfo::MakeFixed(
        ConcreteObjectSize(natural_dimensions, DefaultSize()));
  }
  return sizing_info;
}

}  // namespace mitto
