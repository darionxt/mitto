// Copyright (C) 2012 Google Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/dom/id_target_observer.cc
// Upstream: third_party/blink/renderer/core/dom/id_target_observer_registry.cc

#include "mitto/dom/id_target_observer.h"

#include <vector>

#include "mitto/dom/document.h"
#include "mitto/dom/node.h"

namespace mitto {

IdTargetObserver::IdTargetObserver(Node& scope, const std::u16string& id)
    : scope_(&scope), id_(id) {
  scope.GetDocument().EnsureIdTargetObserverRegistry().AddObserver(*this);
}

IdTargetObserver::~IdTargetObserver() = default;

void IdTargetObserver::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(scope_);
}

void IdTargetObserver::Unregister() {
  if (IdTargetObserverRegistry* const registry =
          scope_->GetDocument().GetIdTargetObserverRegistry()) {
    registry->RemoveObserver(*this);
  }
}

IdTargetObserverRegistry::IdTargetObserverRegistry() = default;

IdTargetObserverRegistry::~IdTargetObserverRegistry() = default;

void IdTargetObserverRegistry::Trace(cppgc::Visitor* visitor) const {
  observers_.Trace(visitor);
}

void IdTargetObserverRegistry::AddObserver(IdTargetObserver& observer) {
  // AddObserver(): an empty ID names nothing.
  if (observer.id().empty()) {
    return;
  }
  observers_.push_back(&observer);
  ++counts_[observer.id()];
}

void IdTargetObserverRegistry::RemoveObserver(IdTargetObserver& observer) {
  bool removed = false;
  observers_.EraseIf([&](IdTargetObserver* registered) {
    if (registered != &observer) {
      return false;
    }
    removed = true;
    return true;
  });
  if (!removed) {
    return;
  }
  if (const auto found = counts_.find(observer.id());
      found != counts_.end() && --found->second == 0) {
    counts_.erase(found);
  }
}

void IdTargetObserverRegistry::NotifyObservers(const Node& scope,
                                               const std::u16string& id) {
  if (id.empty() || !counts_.contains(id)) {
    return;
  }
  const std::vector<IdTargetObserver*> copy = observers_.ToVector();
  for (IdTargetObserver* const observer : copy) {
    if (&observer->scope() != &scope || observer->id() != id) {
      continue;
    }
    // One that an earlier observer's change unregistered hears nothing.
    bool registered = false;
    for (size_t i = 0; i < observers_.size(); ++i) {
      if (observers_[i] == observer) {
        registered = true;
        break;
      }
    }
    if (registered) {
      observer->IdTargetChanged();
    }
  }
}

}  // namespace mitto
