// A Position off the stack.

#ifndef MITTO_DOM_STORED_POSITION_H_
#define MITTO_DOM_STORED_POSITION_H_

#include <stdint.h>

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/position.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Node;

class StoredPosition {
  CPPGC_DISALLOW_NEW();

 public:
  StoredPosition() = default;
  explicit StoredPosition(const Position& position);

  bool IsNull() const { return !anchor_node_; }
  // Whether the node is in a document. One before or after a node that has left
  // its parent is no position any more.
  bool IsConnected() const;
  // The position, whose offset may be past what its node has left while the
  // DOM changes.
  Position ToPosition() const;
  void Trace(cppgc::Visitor* visitor) const;

 private:
  cppgc::Member<Node> anchor_node_;
  uint32_t offset_ = 0;
  PositionAnchorType anchor_type_ = PositionAnchorType::kOffsetInAnchor;
};

}  // namespace mitto

#endif  // MITTO_DOM_STORED_POSITION_H_
