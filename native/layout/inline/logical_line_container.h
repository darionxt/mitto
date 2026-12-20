// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The items of one line. Blink's also holds the lines of ruby annotations,
// which come with ruby.
//
// Upstream: third_party/blink/renderer/core/layout/inline/logical_line_container.h
// Upstream: third_party/blink/renderer/core/layout/inline/logical_line_container.cc

#ifndef MITTO_LAYOUT_INLINE_LOGICAL_LINE_CONTAINER_H_
#define MITTO_LAYOUT_INLINE_LOGICAL_LINE_CONTAINER_H_

#include <cstdint>

#include "mitto/geometry/layout_unit.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class LogicalLineItems;

// A container of the items of a line.
class LogicalLineContainer final
    : public cppgc::GarbageCollected<LogicalLineContainer> {
 public:
  LogicalLineContainer();
  LogicalLineContainer(const LogicalLineContainer&) = delete;
  LogicalLineContainer& operator=(const LogicalLineContainer&) = delete;
  ~LogicalLineContainer();

  void Trace(cppgc::Visitor* visitor) const;

  LogicalLineItems& BaseLine() const { return *base_line_; }

  // The number of fragment items this container will create.
  uint32_t EstimatedFragmentItemCount() const;

  void Clear();
  void Shrink();
  void MoveInBlockDirection(LayoutUnit);

 private:
  cppgc::Member<LogicalLineItems> base_line_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LOGICAL_LINE_CONTAINER_H_
