// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The DOM's StaticRange, whose boundary points stay as they were given, as
// Blink's StaticRange.
//
// Upstream: third_party/blink/renderer/core/dom/static_range.cc

#ifndef MITTO_DOM_STATIC_RANGE_H_
#define MITTO_DOM_STATIC_RANGE_H_

#include <stdint.h>

#include "mitto/dom/node_range.h"

namespace mitto {

namespace bindings {
class ExceptionState;
struct StaticRangeInit;
}  // namespace bindings

class Range;

class StaticRange final : public NodeRange {
 public:
  // new StaticRange().
  static StaticRange* Create(const bindings::StaticRangeInit& init,
                             bindings::ExceptionState& exception_state);
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  StaticRange(Node* start_container,
              uint32_t start_offset,
              Node* end_container,
              uint32_t end_offset);
  ~StaticRange() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Blink's toRange(): a live range of the same boundary points, or null if
  // the offsets are not in their nodes, which throws.
  Range* ToRange(bindings::ExceptionState& exception_state) const;
};

}  // namespace mitto

#endif  // MITTO_DOM_STATIC_RANGE_H_
