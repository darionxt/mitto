// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The items of one line, and of the ruby annotations over and under it.
//
// Upstream: third_party/blink/renderer/core/layout/inline/logical_line_container.h
// Upstream: third_party/blink/renderer/core/layout/inline/logical_line_container.cc

#ifndef MITTO_LAYOUT_INLINE_LOGICAL_LINE_CONTAINER_H_
#define MITTO_LAYOUT_INLINE_LOGICAL_LINE_CONTAINER_H_

#include <cstdint>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/fonts/font_height.h"
#include "mitto/geometry/layout_unit.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class LogicalLineItems;

// Represents a line with optional ruby annotations.
// This is used to pass InlineLayoutAlgorithm::CreateLine() deliverables to
// FragmentItemsBuilder.
class LogicalLineContainer final
    : public cppgc::GarbageCollected<LogicalLineContainer> {
 public:
  LogicalLineContainer();
  LogicalLineContainer(const LogicalLineContainer&) = delete;
  LogicalLineContainer& operator=(const LogicalLineContainer&) = delete;
  ~LogicalLineContainer();

  void Trace(cppgc::Visitor* visitor) const;

  LogicalLineItems& BaseLine() const { return *base_line_; }

  struct AnnotationLine {
    CPPGC_DISALLOW_NEW();

   public:
    AnnotationLine();
    AnnotationLine(FontHeight metrics, LogicalLineItems& line_items);
    AnnotationLine(const AnnotationLine&);
    AnnotationLine& operator=(const AnnotationLine&);
    ~AnnotationLine();

    void Trace(cppgc::Visitor* visitor) const;
    LogicalLineItems* operator->() const { return line_items.Get(); }

    FontHeight metrics;
    cppgc::Member<LogicalLineItems> line_items;
  };
  const HeapValueVector<AnnotationLine>& AnnotationLineList() const {
    return annotation_line_list_;
  }
  void AddAnnotation(FontHeight metrics, LogicalLineItems& line_items);

  // The number of fragment items this container will create.
  uint32_t EstimatedFragmentItemCount() const;

  void Clear();
  void Shrink();
  void MoveInBlockDirection(LayoutUnit);

 private:
  cppgc::Member<LogicalLineItems> base_line_;
  HeapValueVector<AnnotationLine> annotation_line_list_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LOGICAL_LINE_CONTAINER_H_
