// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/logical_line_container.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/inline/logical_line_item.h"

namespace mitto {

LogicalLineContainer::LogicalLineContainer()
    : base_line_(bindings::MakeGarbageCollected<LogicalLineItems>()) {}

LogicalLineContainer::~LogicalLineContainer() = default;

LogicalLineContainer::AnnotationLine::AnnotationLine() = default;
LogicalLineContainer::AnnotationLine::AnnotationLine(
    FontHeight metrics,
    LogicalLineItems& line_items)
    : metrics(metrics), line_items(&line_items) {}
LogicalLineContainer::AnnotationLine::AnnotationLine(const AnnotationLine&) =
    default;
LogicalLineContainer::AnnotationLine&
LogicalLineContainer::AnnotationLine::operator=(const AnnotationLine&) =
    default;
LogicalLineContainer::AnnotationLine::~AnnotationLine() = default;

void LogicalLineContainer::AnnotationLine::Trace(
    cppgc::Visitor* visitor) const {
  visitor->Trace(line_items);
}

void LogicalLineContainer::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(base_line_);
  visitor->Trace(annotation_line_list_);
}

void LogicalLineContainer::AddAnnotation(FontHeight metrics,
                                         LogicalLineItems& line_items) {
  annotation_line_list_.emplace_back(metrics, line_items);
}

void LogicalLineContainer::Clear() {
  base_line_->clear();
  for (AnnotationLine& line : annotation_line_list_) {
    line->clear();
  }
  annotation_line_list_.clear();
}

void LogicalLineContainer::Shrink() {
  base_line_->Shrink(0);
  for (AnnotationLine& line : annotation_line_list_) {
    line->clear();
  }
  annotation_line_list_.resize(0);
}

void LogicalLineContainer::MoveInBlockDirection(LayoutUnit delta) {
  base_line_->MoveInBlockDirection(delta);
  for (AnnotationLine& line : annotation_line_list_) {
    line->MoveInBlockDirection(delta);
  }
}

uint32_t LogicalLineContainer::EstimatedFragmentItemCount() const {
  uint32_t count = 1 + base_line_->size();
  for (const AnnotationLine& line : annotation_line_list_) {
    count += 1 + line->size();
  }
  return count;
}

}  // namespace mitto
