// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/resize_observation.h"

#include "base/check.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/resize_observer.h"
#include "mitto/dom/window.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

// The element that holds the frame of `element`'s document, or null.
Element* FrameOwnerOf(const Element& element) {
  const Window* const window = element.GetDocument().DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  return frame ? frame->Owner() : nullptr;
}

// DisplayLockUtilities::IsInLockedSubtreeCrossingFrames(): whether
// `content-visibility: hidden` keeps `element` from being laid out, on what is
// around it or around its frame.
// Upstream: third_party/blink/renderer/core/display_lock/display_lock_utilities.cc
bool IsInLockedSubtreeCrossingFrames(const Element& element) {
  for (const Element* current = &element; current;
       current = FrameOwnerOf(*current)) {
    Element* const parent = current->FlatTreeParentElement();
    if (parent && IsContentHidden(*parent)) {
      return true;
    }
  }
  return false;
}

}  // namespace

ResizeObservation::ResizeObservation(Element& target,
                                     ResizeObserver& observer,
                                     ResizeObserverBoxOptions observed_box)
    : target_(&target), observer_(&observer), observed_box_(observed_box) {}

ResizeObservation::~ResizeObservation() = default;

void ResizeObservation::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(target_);
  visitor->Trace(observer_);
}

size_t ResizeObservation::TargetDepth() const {
  size_t depth = 0;
  for (const Element* parent = target_.Get(); parent;
       parent = parent->FlatTreeParentElement()) {
    ++depth;
  }
  return depth;
}

bool ResizeObservation::ObservationSizeOutOfSync() const {
  if (observation_size_ == ComputeTargetSize()) {
    return false;
  }
  const Element* const target = target_.Get();
  return target && !IsInLockedSubtreeCrossingFrames(*target);
}

void ResizeObservation::SetObservationSize(
    const LogicalSize& observation_size) {
  observation_size_ = observation_size;
}

LogicalSize ResizeObservation::ComputeTargetSize() const {
  const Element* const target = target_.Get();
  const LayoutObject* const layout_object =
      target ? target->GetLayoutObject() : nullptr;
  if (!layout_object) {
    return LogicalSize();
  }
  gfx::SizeF size;
  if (layout_object->IsSVGChild()) {
    size = ComputeZoomAdjustedSVGBox(observed_box_, *layout_object)
               .value_or(gfx::SizeF());
  } else if (const auto* const layout_box =
                 DynamicTo<LayoutBox>(layout_object)) {
    size =
        ComputeZoomAdjustedBox(observed_box_, *layout_box, layout_box->Style());
  }
  return LogicalSize(LayoutUnit(size.width()), LayoutUnit(size.height()));
}

ResizeObserverData::ResizeObserverData() = default;
ResizeObserverData::~ResizeObserverData() = default;

void ResizeObserverData::Trace(cppgc::Visitor* visitor) const {
  observations_.Trace(visitor);
}

ResizeObservation* ResizeObserverData::Find(
    const ResizeObserver& observer) const {
  for (size_t i = 0; i < observations_.size(); ++i) {
    if (&observations_[i]->Observer() == &observer) {
      return observations_[i];
    }
  }
  return nullptr;
}

void ResizeObserverData::Add(ResizeObservation& observation) {
  DCHECK(!Find(observation.Observer()));
  observations_.push_back(&observation);
}

void ResizeObserverData::Remove(const ResizeObserver& observer) {
  if (ResizeObservation* const observation = Find(observer)) {
    observation->Stop();
    observations_.EraseIf([observation](const ResizeObservation* each) {
      return each == observation;
    });
  }
}

}  // namespace mitto
