// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The DOM's AbstractRange: two boundary points, each a node and an offset in
// it, which Range keeps live and StaticRange keeps as they were given, or two
// offsets in the value of a text control, which OpaqueRange keeps live and
// has no nodes for, as Blink's AbstractRange leaves its offsets to each.
//
// Upstream: third_party/blink/renderer/core/dom/abstract_range.cc

#ifndef MITTO_DOM_ABSTRACT_RANGE_H_
#define MITTO_DOM_ABSTRACT_RANGE_H_

#include <stdint.h>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Node;

class AbstractRange : public bindings::ScriptWrappable {
 public:
  AbstractRange(Node* start_container,
                uint32_t start_offset,
                Node* end_container,
                uint32_t end_offset);
  ~AbstractRange() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface. An OpaqueRange has no containers.
  Node* StartContainer() const { return start_container_.Get(); }
  virtual uint32_t StartOffset() const;
  Node* EndContainer() const { return end_container_.Get(); }
  virtual uint32_t EndOffset() const;
  virtual bool Collapsed() const;

  // The DOM standard's length of a node: its data's or its children's.
  static uint32_t LengthOfContents(const Node& node);

 protected:
  cppgc::Member<Node> start_container_;
  uint32_t start_offset_;
  cppgc::Member<Node> end_container_;
  uint32_t end_offset_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ABSTRACT_RANGE_H_
