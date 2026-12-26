// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The box of a ::marker of `list-style-position: outside`, which stands beside
// the first line of its list item. It is the first child there, as an atomic
// inline, but does not make the item one of inline children: what makes boxes
// goes by it as by a positioned box.
//
// Upstream: third_party/blink/renderer/core/layout/list/layout_outside_list_marker.h
// Upstream: third_party/blink/renderer/core/layout/list/layout_outside_list_marker.cc

#ifndef MITTO_LAYOUT_LIST_LAYOUT_OUTSIDE_LIST_MARKER_H_
#define MITTO_LAYOUT_LIST_LAYOUT_OUTSIDE_LIST_MARKER_H_

#include "mitto/layout/casting.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"

namespace mitto {

class LayoutOutsideListMarker final : public LayoutBlockFlow {
 public:
  explicit LayoutOutsideListMarker(Node* node);

  const char* GetName() const override;

  // Whether it takes a line for itself, as in quirks mode before a list.
  bool NeedsOccupyWholeLine() const;

  // Whether it shows a symbol or an image, whose size is not Chrome's yet.
  bool HasStandInSize() const { return has_stand_in_size_; }
  void SetHasStandInSize(bool has_stand_in_size) {
    has_stand_in_size_ = has_stand_in_size;
  }

 private:
  bool has_stand_in_size_ = false;
};

template <>
struct DowncastTraits<LayoutOutsideListMarker> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutOutsideListMarker();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LIST_LAYOUT_OUTSIDE_LIST_MARKER_H_
