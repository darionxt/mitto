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

#include <utility>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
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

IdTargetObserverRegistry::Bucket::Bucket() = default;

IdTargetObserverRegistry::Bucket::~Bucket() = default;

void IdTargetObserverRegistry::Bucket::Trace(cppgc::Visitor* visitor) const {
  observers.Trace(visitor);
}

IdTargetObserverRegistry::IdTargetObserverRegistry() = default;

IdTargetObserverRegistry::~IdTargetObserverRegistry() = default;

void IdTargetObserverRegistry::Trace(cppgc::Visitor* visitor) const {
  buckets_.Trace(visitor);
  visitor->Trace(notifying_target_);
}

void IdTargetObserverRegistry::AddObserver(IdTargetObserver& observer) {
  // AddObserver(): an empty ID names nothing.
  if (observer.id().empty() || observer.registered_) {
    return;
  }
  size_t place;
  if (const auto found = bucket_of_.find(observer.id());
      found != bucket_of_.end()) {
    place = found->second;
  } else {
    if (free_buckets_.empty()) {
      place = buckets_.size();
      buckets_.push_back(bindings::MakeGarbageCollected<Bucket>());
    } else {
      place = free_buckets_.back();
      free_buckets_.pop_back();
    }
    bucket_of_.emplace(observer.id(), place);
  }
  HeapVector<IdTargetObserver>& observers = buckets_[place]->observers;
  observer.registered_ = true;
  observer.place_ = observers.size();
  observers.push_back(&observer);
}

void IdTargetObserverRegistry::RemoveObserver(IdTargetObserver& observer) {
  if (!observer.registered_) {
    return;
  }
  observer.registered_ = false;
  const auto found = bucket_of_.find(observer.id());
  HeapVector<IdTargetObserver>& observers = buckets_[found->second]->observers;
  // The last observer of the bucket takes its place.
  IdTargetObserver* const last = observers.back();
  observers.set(observer.place_, last);
  last->place_ = observer.place_;
  observers.pop_back();
  if (observers.empty()) {
    free_buckets_.push_back(found->second);
    bucket_of_.erase(found);
  }
}

void IdTargetObserverRegistry::NotifyObservers(const std::u16string& id) {
  const auto found = bucket_of_.find(id);
  if (found == bucket_of_.end()) {
    return;
  }
  // A copy of the bucket, which the collector traces from the stack, so that
  // an observer that an earlier one unregisters stays alive to be skipped.
  HeapVector<IdTargetObserver> copy;
  for (IdTargetObserver* const observer :
       buckets_[found->second]->observers.ToVector()) {
    copy.push_back(observer);
  }
  // An observer that hears may tell those of another ID, after which the
  // element that the others of this one found stays theirs.
  std::optional<std::u16string> outer_id =
      std::exchange(notifying_id_, std::u16string(id));
  const bool outer_known = std::exchange(notifying_target_known_, false);
  Element* const outer_target = notifying_target_.Get();
  notifying_target_ = nullptr;
  for (IdTargetObserver* const observer : copy.ToVector()) {
    if (observer->registered()) {
      observer->IdTargetChanged();
    }
  }
  notifying_id_ = std::move(outer_id);
  notifying_target_known_ = outer_known;
  notifying_target_ = outer_target;
}

std::optional<Element*> IdTargetObserverRegistry::TargetWhileNotifying(
    const std::u16string& id) const {
  if (!notifying_target_known_ || notifying_id_ != id) {
    return std::nullopt;
  }
  return notifying_target_.Get();
}

void IdTargetObserverRegistry::RememberTargetWhileNotifying(
    const std::u16string& id,
    Element* target) {
  if (notifying_id_ == id) {
    notifying_target_known_ = true;
    notifying_target_ = target;
  }
}

}  // namespace mitto
