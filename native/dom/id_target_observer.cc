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

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"

namespace mitto {

IdTargetObserver::IdTargetObserver(Node& scope, const std::u16string& id)
    : registry_(IdTargetObserverRegistry::Of(scope, /*create=*/true)), id_(id) {
  registry_->AddObserver(*this);
}

IdTargetObserver::~IdTargetObserver() = default;

void IdTargetObserver::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(registry_);
}

void IdTargetObserver::Unregister() {
  registry_->RemoveObserver(*this);
}

// static
IdTargetObserverRegistry* IdTargetObserverRegistry::Of(Node& scope,
                                                       bool create) {
  if (scope.IsShadowRoot()) {
    auto& shadow_root = static_cast<ShadowRoot&>(scope);
    return create ? &shadow_root.EnsureIdTargetObserverRegistry()
                  : shadow_root.GetIdTargetObserverRegistry();
  }
  Document& document = scope.GetDocument();
  return create ? &document.EnsureIdTargetObserverRegistry()
                : document.GetIdTargetObserverRegistry();
}

IdTargetObserverRegistry::IdTargetObserverRegistry() = default;

IdTargetObserverRegistry::~IdTargetObserverRegistry() = default;

void IdTargetObserverRegistry::Trace(cppgc::Visitor* visitor) const {
  observers_.Trace(visitor);
}

void IdTargetObserverRegistry::AddObserver(IdTargetObserver& observer) {
  // AddObserver(): an empty ID names nothing.
  if (observer.id().empty() || observer.registered_) {
    return;
  }
  observer.registered_ = true;
  observers_.push_back(&observer);
  ++counts_[observer.id()];
}

void IdTargetObserverRegistry::RemoveObserver(IdTargetObserver& observer) {
  if (!observer.registered_) {
    return;
  }
  observer.registered_ = false;
  observers_.EraseIf(
      [&](IdTargetObserver* registered) { return registered == &observer; });
  if (const auto found = counts_.find(observer.id());
      found != counts_.end() && --found->second == 0) {
    counts_.erase(found);
  }
}

void IdTargetObserverRegistry::NotifyObservers(const std::u16string& id) {
  if (id.empty() || !counts_.contains(id)) {
    return;
  }
  // The observers of the ID, in a list that the collector traces from the
  // stack, so that one that an earlier observer unregisters stays alive to
  // be skipped.
  HeapVector<IdTargetObserver> copy;
  for (IdTargetObserver* const observer : observers_.ToVector()) {
    if (observer->id() == id) {
      copy.push_back(observer);
    }
  }
  for (IdTargetObserver* const observer : copy.ToVector()) {
    if (observer->registered()) {
      observer->IdTargetChanged();
    }
  }
}

}  // namespace mitto
