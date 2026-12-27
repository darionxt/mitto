// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/list/layout_list_marker_image.h

#ifndef MITTO_LAYOUT_LIST_LAYOUT_LIST_MARKER_IMAGE_H_
#define MITTO_LAYOUT_LIST_LAYOUT_LIST_MARKER_IMAGE_H_

#include "mitto/geometry/physical_size.h"
#include "mitto/layout/layout_image.h"
#include "mitto/layout/natural_sizing_info.h"

namespace mitto {

class Document;

// The image of `list-style-image` in a marker.
class LayoutListMarkerImage final : public LayoutImage {
 public:
  explicit LayoutListMarkerImage(Document& document);

  const char* GetName() const override;

  void GeneratedImageFailed(bool is_at_once) override;
  PhysicalNaturalSizingInfo GetNaturalDimensions() const override;

 private:
  PhysicalSize DefaultSize() const;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LIST_LAYOUT_LIST_MARKER_IMAGE_H_
