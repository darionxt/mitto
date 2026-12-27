// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/anchor_map.cc
// Upstream: third_party/blink/renderer/core/layout/anchor_scope.cc
// Upstream: third_party/blink/renderer/core/layout/naming_scope.cc

#include "mitto/layout/anchor_map.h"

#include "base/check.h"
#include "base/hash/hash.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_anchor_types.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

namespace {

// NamingScope::FindScopeElement(), for `anchor-scope`.
const Element* FindScopeElement(const ScopedCssName& name,
                                const Element& start) {
  for (const Element* element = &start; element;
       element = layout_tree_builder_traversal::ParentElement(*element)) {
    const ComputedStyle* const style = element->BoxStyle();
    if (style && style->AnchorScope().Contains(name)) {
      return element;
    }
  }
  return nullptr;
}

const Element& ElementOf(const LayoutObject& layout_object) {
  const Node* const node = layout_object.GetNode();
  CHECK(node && node->IsElementNode());
  return *static_cast<const Element*>(node);
}

// Whether an animation of `layout_object` has a transform, also one that is
// paused, or fills after its end. Blink asks for one that the compositor runs
// by now, for which it lays out again once it does so. Nothing here goes by the
// answer but an animation that plays.
bool HasRunningTransformAnimation(const LayoutObject& layout_object) {
  return layout_object.Style().HasCurrentTransformRelatedAnimation();
}

}  // namespace

// static
AnchorKey AnchorKey::ForName(const ScopedCssName& name,
                             const LayoutObject& user) {
  DCHECK(!name.name.empty());
  AnchorKey key;
  key.name_ = name;
  key.element_ = FindScopeElement(name, ElementOf(user));
  return key;
}

// static
AnchorKey AnchorKey::ForImplicitAnchor(const Element& anchor) {
  AnchorKey key;
  key.element_ = &anchor;
  return key;
}

bool AnchorKey::operator==(const AnchorKey& other) const {
  return element_ == other.element_ && name_ == other.name_;
}

size_t AnchorKey::Hash() const {
  return base::HashCombine(0u, name_.name, name_.tree.value(), element_.Get());
}

void AnchorKey::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
}

AnchorReference::AnchorReference(const Element& element,
                                 const TransformState& transform_state,
                                 bool is_out_of_flow,
                                 bool has_running_transform_animation)
    : transform_state_(transform_state),
      element_(&element),
      is_out_of_flow_(is_out_of_flow),
      has_running_transform_animation_(has_running_transform_animation) {}

AnchorReference::~AnchorReference() = default;

void AnchorReference::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  visitor->Trace(next_);
}

const LayoutObject* AnchorReference::GetLayoutObject() const {
  return element_->GetLayoutObject();
}

PhysicalRect AnchorReference::TransformedBoundingRect() const {
  return PhysicalRect::EnclosingRect(
      transform_state_.MappedQuad().BoundingBox());
}

AnchorMap::AnchorMap() = default;

AnchorMap::~AnchorMap() = default;

void AnchorMap::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(entries_);
}

void AnchorMap::Entry::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(key);
  visitor->Trace(first);
}

const AnchorReference* AnchorMap::Find(
    const LayoutBox& query_box,
    const LayoutObject* actual_containing_block,
    const AnchorKey& key) const {
  const std::optional<size_t> index = Find(key);
  if (!index) {
    return nullptr;
  }
  for (const AnchorReference* reference = entries_[*index].first.Get();
       reference; reference = reference->Next()) {
    const LayoutObject* const anchor = reference->GetLayoutObject();
    if (!anchor || anchor == &query_box ||
        (reference->IsOutOfFlow() && !anchor->IsBeforeInPreOrder(query_box))) {
      continue;
    }

    // If an actual containing block has been specified, it means that we may
    // have found an anchor that isn't acceptable, due to an inconsistency
    // between the actual (CSS) containing block chain, and the physical
    // fragment tree structure. This happens for OOFs in block fragmentation.
    if (actual_containing_block &&
        !anchor->Container()->IsContainedBy(actual_containing_block)) {
      continue;
    }
    return reference;
  }
  return nullptr;
}

void AnchorMap::Set(const AnchorKey& key,
                    const LayoutObject& layout_object,
                    const TransformState& transform_state,
                    SetOptions options) {
  Set(key, bindings::MakeGarbageCollected<AnchorReference>(
               ElementOf(layout_object), transform_state,
               /*is_out_of_flow=*/options == SetOptions::kOutOfFlow,
               HasRunningTransformAnimation(layout_object)));
}

std::optional<size_t> AnchorMap::Find(const AnchorKey& key) const {
  const auto [first, last] = index_.equal_range(key.Hash());
  for (auto it = first; it != last; ++it) {
    if (entries_[it->second].key == key) {
      return it->second;
    }
  }
  return std::nullopt;
}

void AnchorMap::Set(const AnchorKey& key, AnchorReference* reference) {
  DCHECK(!reference->next_);
  const std::optional<size_t> index = Find(key);
  if (!index) {
    index_.emplace(key.Hash(), entries_.size());
    entries_.push_back({.key = key, .first = reference});
    return;
  }

  // If this is a fragment of the existing |LayoutObject|, unite the rect.
  Entry& entry = entries_[*index];
  for (AnchorReference* existing = entry.first.Get(); existing;
       existing = existing->next_.Get()) {
    if (existing->element_ == reference->element_) {
      gfx::RectF rect = existing->transform_state_.MappedQuad().BoundingBox();
      rect.Union(reference->transform_state_.MappedQuad().BoundingBox());
      existing->transform_state_ = TransformState(
          TransformState::kApplyTransformDirection, gfx::QuadF(rect));
      return;
    }
  }

  // When out-of-flow objects are involved, callers can't guarantee the call
  // order. Insert into the list in the reverse tree order.
  const LayoutObject* const layout_object = reference->GetLayoutObject();
  CHECK(layout_object);
  AnchorReference* previous = nullptr;
  AnchorReference* next = entry.first.Get();
  while (next && layout_object->IsBeforeInPreOrder(*next->GetLayoutObject())) {
    previous = next;
    next = next->next_.Get();
  }
  reference->next_ = next;
  if (previous) {
    previous->next_ = reference;
  } else {
    entry.first = reference;
  }
}

void AnchorMap::Merge(const AnchorMap& other) {
  for (const Entry& entry : other.entries_) {
    for (const AnchorReference* reference = entry.first.Get(); reference;
         reference = reference->Next()) {
      const LayoutObject* const layout_object = reference->GetLayoutObject();
      DCHECK(layout_object);
      if (layout_object) {
        Set(entry.key, bindings::MakeGarbageCollected<AnchorReference>(
                           reference->GetElement(), reference->transform_state_,
                           reference->IsOutOfFlow(),
                           reference->HasRunningTransformAnimation()));
      }
    }
  }
}

void AnchorMap::SetFromChild(const PhysicalFragment& child,
                             PhysicalOffset offset,
                             const LayoutObject& container_object,
                             PhysicalSize container_size,
                             SetOptions options) {
  // Null for a line and a column, which have no transform.
  const LayoutObject* const child_object = child.GetLayoutObject();
  const bool has_running_transform_animation =
      child_object && HasRunningTransformAnimation(*child_object);
  for (const Entry& entry : child.GetAnchorMap()->entries_) {
    for (const AnchorReference* reference = entry.first.Get(); reference;
         reference = reference->Next()) {
      const LayoutObject* const layout_object = reference->GetLayoutObject();
      DCHECK(layout_object);
      if (!layout_object) {
        continue;
      }
      TransformState transform_state(reference->transform_state_);
      UpdateTransformState(child, offset, container_object, container_size,
                           transform_state);
      Set(entry.key, bindings::MakeGarbageCollected<AnchorReference>(
                         reference->GetElement(), transform_state,
                         options == SetOptions::kOutOfFlow,
                         has_running_transform_animation ||
                             reference->HasRunningTransformAnimation()));
    }
  }
}

}  // namespace mitto
