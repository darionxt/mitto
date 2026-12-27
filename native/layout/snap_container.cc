// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/snap_container.h"

#include <utility>

#include "base/check_op.h"
#include "mitto/dom/element.h"
#include "mitto/layout/snap_selection_strategy.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {
namespace {

// Has `ids` name `new_ids`. Returns whether it did not.
bool UpdateTargetIds(std::optional<TargetSnapAreaIds>& ids,
                     const TargetSnapAreaIds& new_ids) {
  if (ids == new_ids) {
    return false;
  }
  ids = new_ids;
  return true;
}

}  // namespace

SnapContainer::SnapContainer(
    SnapContainerData data,
    const HeapValueVector<cppgc::Member<Element>>& elements)
    : data_(std::move(data)) {
  SetAreaElements(elements);
}

SnapContainer::~SnapContainer() = default;

void SnapContainer::Trace(cppgc::Visitor* visitor) const {
  area_elements_.Trace(visitor);
}

void SnapContainer::SetData(
    SnapContainerData data,
    const HeapValueVector<cppgc::Member<Element>>& elements) {
  data_ = std::move(data);
  SetAreaElements(elements);
}

void SnapContainer::SetAreaElements(
    const HeapValueVector<cppgc::Member<Element>>& elements) {
  CHECK_EQ(elements.size(), data_.areas().size());
  area_elements_.clear();
  for (Element* const element : elements) {
    area_elements_.push_back(element);
  }
}

std::optional<gfx::PointF> SnapContainer::FindSnapPositionAndSetTarget(
    const SnapSelectionStrategy& strategy) {
  if (data_.areas().empty()) {
    return std::nullopt;
  }
  const SnapPositionData snap = data_.FindSnapPosition(strategy);
  // Update the targets whether we found a snap position or not, as we may have
  // to clear them if we are no longer snapped.
  data_.set_target_ids(snap.target_ids);
  if (snap.type == SnapPositionData::Type::kNone) {
    return std::nullopt;
  }
  return snap.position;
}

void SnapContainer::UpdateFocus() {
  for (size_t i = 0; i < area_elements_.size(); ++i) {
    data_.set_has_focus_within(i, area_elements_[i]->HasFocusWithin());
  }
}

bool SnapContainer::UpdateScrollSnapChangeTargets() {
  return UpdateTargetIds(scroll_snap_change_target_ids_, data_.target_ids());
}

bool SnapContainer::UpdateScrollSnapChangingTargets() {
  return UpdateTargetIds(scroll_snap_changing_target_ids_, data_.target_ids());
}

SnapContainer::Targets SnapContainer::EventTargets(
    bool is_horizontal_writing_mode) const {
  Element* const x = EventTarget(data_.target_ids().x);
  Element* const y = EventTarget(data_.target_ids().y);
  return is_horizontal_writing_mode ? Targets{.block = y, .inline_ = x}
                                    : Targets{.block = x, .inline_ = y};
}

Element* SnapContainer::EventTarget(SnapAreaId id) const {
  if (!id) {
    return nullptr;
  }
  for (size_t i = 0; i < area_elements_.size(); ++i) {
    if (data_.areas()[i].id == id) {
      Element* const element = area_elements_[i];
      // PseudoElement keeps the element that it is for as the parent of its
      // box.
      return element->GetPseudoId() == kPseudoIdNone
                 ? element
                 : static_cast<Element*>(element->BoxState().parent.Get());
    }
  }
  return nullptr;
}

}  // namespace mitto
