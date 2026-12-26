// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_map.cc

#include "mitto/style/cascade_map.h"

#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"

namespace mitto {

// Most elements get a few dozen declarations, and the user agent sheet's
// alone are not many more.
constexpr size_t kExpectedDeclarations = 128;

CascadeMap::CascadeMap() {
  nodes_.reserve(kExpectedDeclarations);
}

CascadeMap::~CascadeMap() = default;

void CascadeMap::Add(const CssPropertyRef& property, CascadePriority priority) {
  DCHECK(!property.Get().Has(CssProperty::kSurrogate));
  uint32_t* next = &MutableHead(property);
  DCHECK(*next == kNone || priority.ForLayerComparison() >=
                               nodes_[*next].priority.ForLayerComparison());
  // Most are the highest yet. An important one can be below others that came
  // before it, and any can be below an important one.
  const uint32_t added = base::checked_cast<uint32_t>(nodes_.size());
  while (*next != kNone && priority < nodes_[*next].priority) {
    next = &nodes_[*next].next;
  }
  const uint32_t below = *next;
  *next = added;
  // Invalidates `next`.
  nodes_.push_back({.priority = priority, .next = below});
}

CascadePriority* CascadeMap::Find(const CssPropertyRef& property) {
  const uint32_t head = Head(property);
  return head == kNone ? nullptr : &nodes_[head].priority;
}

const CascadePriority* CascadeMap::Find(const CssPropertyRef& property) const {
  const uint32_t head = Head(property);
  return head == kNone ? nullptr : &nodes_[head].priority;
}

const CascadePriority* CascadeMap::FindOrigin(const CssPropertyRef& property,
                                              CascadeOrigin origin) const {
  return FindIf(property, [origin](CascadePriority priority) {
    return origin >= priority.Origin();
  });
}

const CascadePriority* CascadeMap::FindRevertLayer(
    const CssPropertyRef& property,
    CascadePriority revert_from) const {
  const uint64_t layer = revert_from.ForLayerComparison();
  return FindIf(property, [layer](CascadePriority priority) {
    return priority.ForLayerComparison() < layer;
  });
}

const CascadePriority* CascadeMap::FindRevertRule(
    const CssPropertyRef& property,
    CascadePriority revert_from) const {
  // From an important declaration, Blink goes back to an animation too, and
  // takes its indices for those of a rule.
  return FindIf(property, [revert_from](CascadePriority priority) {
    return priority < revert_from &&
           priority.Origin() != CascadeOrigin::kAnimation &&
           priority.RuleIndex() != revert_from.RuleIndex();
  });
}

void CascadeMap::Reset() {
  longhands_.Reset();
  custom_properties_.clear();
  custom_property_names_.clear();
  nodes_.clear();
}

void CascadeMap::ClearApplied() {
  for (Node& node : nodes_) {
    node.priority.SetIsApplied(false);
  }
}

uint32_t CascadeMap::Head(const CssPropertyRef& property) const {
  if (property.IsCustomProperty()) {
    const auto found = custom_properties_.find(property.custom_property_name());
    return found == custom_properties_.end() ? kNone : found->second;
  }
  return longhands_.Has(property.id())
             ? heads_[static_cast<size_t>(property.id())]
             : kNone;
}

uint32_t& CascadeMap::MutableHead(const CssPropertyRef& property) {
  if (property.IsCustomProperty()) {
    const std::u16string_view name = property.custom_property_name();
    const auto [found, is_new] = custom_properties_.try_emplace(name, kNone);
    if (is_new) {
      custom_property_names_.push_back(name);
    }
    return found->second;
  }
  uint32_t& head = heads_[static_cast<size_t>(property.id())];
  if (!longhands_.Has(property.id())) {
    longhands_.Set(property.id());
    head = kNone;
  }
  return head;
}

template <typename Predicate>
const CascadePriority* CascadeMap::FindIf(const CssPropertyRef& property,
                                          Predicate matches) const {
  for (uint32_t i = Head(property); i != kNone; i = nodes_[i].next) {
    if (matches(nodes_[i].priority)) {
      return &nodes_[i].priority;
    }
  }
  return nullptr;
}

}  // namespace mitto
