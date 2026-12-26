#include "mitto/dom/stored_position.h"

#include "mitto/dom/node.h"
#include "mitto/dom/position.h"

namespace mitto {

StoredPosition::StoredPosition(const Position& position)
    : anchor_node_(position.AnchorNode()),
      offset_(position.IsOffsetInAnchor() ? position.OffsetInContainerNode()
                                          : 0),
      anchor_type_(position.AnchorType()) {}

bool StoredPosition::IsConnected() const {
  return anchor_node_ && anchor_node_->IsConnected();
}

Position StoredPosition::ToPosition() const {
  if (!anchor_node_) {
    return Position();
  }
  if (anchor_type_ != PositionAnchorType::kOffsetInAnchor) {
    return Position::CreateWithoutValidation(*anchor_node_, anchor_type_);
  }
  return Position::CreateWithoutValidation(*anchor_node_, offset_);
}

void StoredPosition::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(anchor_node_);
}

}  // namespace mitto
