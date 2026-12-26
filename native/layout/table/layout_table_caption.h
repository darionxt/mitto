// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The caption of a table, which is a block container.
//
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_caption.h
// Upstream: third_party/blink/renderer/core/layout/table/layout_table_caption.cc

#ifndef MITTO_LAYOUT_TABLE_LAYOUT_TABLE_CAPTION_H_
#define MITTO_LAYOUT_TABLE_LAYOUT_TABLE_CAPTION_H_

#include "mitto/layout/layout_block_flow.h"

namespace mitto {

class LayoutTableCaption final : public LayoutBlockFlow {
 public:
  explicit LayoutTableCaption(Node* node);

  const char* GetName() const override;
  bool CreatesNewFormattingContext() const override;
};

template <>
struct DowncastTraits<LayoutTableCaption> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsTableCaption();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_LAYOUT_TABLE_CAPTION_H_
