// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011, 2012 Apple Inc. All rights
// reserved.
//
// Portions are Copyright (C) 1998 Netscape Communications Corporation.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@gmail.com>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
// Copyright (C) 2003, 2009, 2012 Apple Inc. All rights reserved.
//
// Other contributors:
//   Robert O'Callahan <roc+@cs.cmu.edu>
//   David Baron <dbaron@dbaron.org>
//   Christian Biesinger <cbiesinger@web.de>
//   Randall Jesup <rjesup@wgate.com>
//   Roland Mainz <roland.mainz@informatik.med.uni-giessen.de>
//   Josh Soref <timeless@mac.com>
//   Boris Zbarsky <bzbarsky@mit.edu>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301, USA
//
// Alternatively, the contents of this file may be used under the terms
// of either the Mozilla Public License Version 1.1, found at
// http://www.mozilla.org/MPL/ (the "MPL") or the GNU General Public
// License Version 2.0, found at http://www.fsf.org/copyleft/gpl.html
// (the "GPL"), in which case the provisions of the MPL or the GPL are
// applicable instead of those above.  If you wish to allow use of your
// version of this file only under the terms of one of those two
// licenses (the MPL or the GPL) and not to allow others to use your
// version of this file under the LGPL, indicate your decision by
// deletingthe provisions above and replace them with the notice and
// other provisions required by the MPL or the GPL, as the case may be.
// If you do not delete the provisions above, a recipient may use your
// version of this file under any of the LGPL, the MPL or the GPL.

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
  visitor->Trace(area_elements_);
  visitor->Trace(snapped_query_target_x_);
  visitor->Trace(snapped_query_target_y_);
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

bool SnapContainer::UpdateScrollSnapChangingTargets(
    const TargetSnapAreaIds& target_ids) {
  return UpdateTargetIds(scroll_snap_changing_target_ids_, target_ids);
}

SnapContainer::Targets SnapContainer::EventTargets(
    const TargetSnapAreaIds& target_ids,
    bool is_horizontal_writing_mode) const {
  Element* const x = EventTarget(target_ids.x);
  Element* const y = EventTarget(target_ids.y);
  return is_horizontal_writing_mode ? Targets{.block = y, .inline_ = x}
                                    : Targets{.block = x, .inline_ = y};
}

Element* SnapContainer::EventTarget(SnapAreaId id) const {
  Element* const element = AreaElement(id);
  // PseudoElement keeps the element that it is for as the parent of its box.
  return !element || element->GetPseudoId() == kPseudoIdNone
             ? element
             : static_cast<Element*>(element->BoxState().parent.Get());
}

Element* SnapContainer::AreaElement(SnapAreaId id) const {
  if (!id) {
    return nullptr;
  }
  for (size_t i = 0; i < area_elements_.size(); ++i) {
    if (data_.areas()[i].id == id) {
      return area_elements_[i];
    }
  }
  return nullptr;
}

void SnapContainer::SetSnappedQueryTargets(
    const TargetSnapAreaIds& target_ids) {
  snapped_query_target_x_ = AreaElement(target_ids.x);
  snapped_query_target_y_ = AreaElement(target_ids.y);
}

}  // namespace mitto
