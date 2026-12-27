// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_resolver.cc

#include "mitto/style/cascade_resolver.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/containers/adapters.h"
#include "mitto/css/css_variable_data.h"

namespace mitto {

CascadeResolver::Node::Node(Type type) : type(type) {}
CascadeResolver::Node::Node(const Node&) = default;
CascadeResolver::Node& CascadeResolver::Node::operator=(const Node&) = default;
CascadeResolver::Node::~Node() = default;

// static
CascadeResolver::Node CascadeResolver::Node::Property(
    const CssPropertyRef& property) {
  Node node(Type::kProperty);
  node.property = property;
  return node;
}

// static
CascadeResolver::Node CascadeResolver::Node::Attribute(std::u16string name) {
  Node node(Type::kAttribute);
  node.name = std::move(name);
  return node;
}

// static
CascadeResolver::Node CascadeResolver::Node::LocalVariable(
    std::u16string name,
    const StyleRuleFunction* function) {
  Node node(Type::kLocalVariable);
  node.name = std::move(name);
  node.function = function;
  return node;
}

// static
CascadeResolver::Node CascadeResolver::Node::Function(
    const StyleRuleFunction* function) {
  Node node(Type::kFunction);
  node.function = function;
  return node;
}

bool CascadeResolver::Node::IsSame(const Node& other) const {
  return type == other.type && property == other.property &&
         name == other.name && function == other.function;
}

CascadeResolver::CascadeResolver() = default;

CascadeResolver::~CascadeResolver() = default;

bool CascadeResolver::DetectCycle(const Node& node) {
  const size_t index = Find(node);
  if (index == kNone) {
    return false;
  }
  cycle_start_ = std::min(cycle_start_, index);
  cycle_end_ = stack_.size();
  DCHECK(InCycle());
  return true;
}

const CssPropertyRef* CascadeResolver::CurrentProperty() const {
  for (const Node& node : base::Reversed(stack_)) {
    if (node.property) {
      return &*node.property;
    }
  }
  return nullptr;
}

bool CascadeResolver::AllowSubstitution(const CssVariableData& data) const {
  if (!data.IsAnimationTainted()) {
    return true;
  }
  const CssPropertyRef* const property = CurrentProperty();
  return !property || !property->Get().IsAnimationAffecting();
}

size_t CascadeResolver::Find(const Node& node) const {
  const auto found = std::ranges::find_if(
      stack_, [&](const Node& locked) { return locked.IsSame(node); });
  return found == stack_.end() ? kNone
                               : static_cast<size_t>(found - stack_.begin());
}

CascadeResolver::AutoLock::AutoLock(const Node& node, CascadeResolver& resolver)
    : resolver_(resolver) {
  DCHECK(!resolver.IsLocked(node));
  resolver_.stack_.push_back(node);
}

CascadeResolver::AutoLock::~AutoLock() {
  resolver_.stack_.pop_back();
  if (resolver_.cycle_end_ != kNone) {
    resolver_.cycle_end_ =
        std::min(resolver_.cycle_end_, resolver_.stack_.size());
  }
  if (resolver_.cycle_end_ <= resolver_.cycle_start_) {
    resolver_.cycle_start_ = kNone;
    resolver_.cycle_end_ = kNone;
  }
}

CascadeResolver::ShorthandCache::ShorthandCache() = default;

CascadeResolver::ShorthandCache::~ShorthandCache() = default;

}  // namespace mitto
