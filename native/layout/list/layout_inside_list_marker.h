// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of a ::marker of `list-style-position: inside`, which starts the
// lines of its list item.
//
// Upstream: third_party/blink/renderer/core/layout/list/layout_inside_list_marker.h
// Upstream: third_party/blink/renderer/core/layout/list/layout_inside_list_marker.cc

#ifndef MITTO_LAYOUT_LIST_LAYOUT_INSIDE_LIST_MARKER_H_
#define MITTO_LAYOUT_LIST_LAYOUT_INSIDE_LIST_MARKER_H_

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

class LayoutInsideListMarker final : public LayoutInline {
 public:
  explicit LayoutInsideListMarker(Node* node);

  const char* GetName() const override;
};

template <>
struct DowncastTraits<LayoutInsideListMarker> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutInsideListMarker();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LIST_LAYOUT_INSIDE_LIST_MARKER_H_
