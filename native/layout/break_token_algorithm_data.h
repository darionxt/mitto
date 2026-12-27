// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a layout algorithm keeps in the break token of its box for the next
// fragment. In Blink flexible boxes and grids have such data too.
//
// Upstream: third_party/blink/renderer/core/layout/break_token_algorithm_data.h

#ifndef MITTO_LAYOUT_BREAK_TOKEN_ALGORITHM_DATA_H_
#define MITTO_LAYOUT_BREAK_TOKEN_ALGORITHM_DATA_H_

#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// Nothing derived from it points to anything on the heap, so that there is
// nothing to trace.
class BreakTokenAlgorithmData
    : public cppgc::GarbageCollected<BreakTokenAlgorithmData> {
 public:
  enum DataType {
    kTableData,
    kTableRowData,
    kMulticolData,
    kFieldsetData,
  };

  BreakTokenAlgorithmData(const BreakTokenAlgorithmData&) = delete;
  BreakTokenAlgorithmData& operator=(const BreakTokenAlgorithmData&) = delete;

  // One note about type checking and downcasting: It's generally not safe to
  // assume that a node has a specific break token data type. Break tokens
  // aren't always created by the layout algorithm normally associated with a
  // given node type, e.g. if we add a break-before break token.
  DataType Type() const { return type_; }

  void Trace(cppgc::Visitor* visitor) const {}

 protected:
  explicit BreakTokenAlgorithmData(DataType type);
  // Not virtual, as the heap destroys an object as the class it was made as.
  ~BreakTokenAlgorithmData() = default;

 private:
  const DataType type_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_BREAK_TOKEN_ALGORITHM_DATA_H_
