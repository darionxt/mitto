// Copyright (C) 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/child_list_mutation_scope.h"

#include <algorithm>
#include <vector>

#include "base/check.h"
#include "base/no_destructor.h"
#include "mitto/dom/mutation_observer.h"
#include "mitto/dom/mutation_record.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_list.h"

namespace mitto {

namespace {

// Blink's accumulator map: one accumulator for a node while any scope of it is
// on the stack, empty while none is.
using Accumulators =
    std::vector<cppgc::Persistent<ChildListMutationAccumulator>>;

Accumulators& GetAccumulators() {
  static base::NoDestructor<Accumulators> accumulators;
  return *accumulators;
}

}  // namespace

// static
ChildListMutationAccumulator* ChildListMutationAccumulator::GetOrCreate(
    Node& target) {
  Accumulators& accumulators = GetAccumulators();
  for (const cppgc::Persistent<ChildListMutationAccumulator>& accumulator :
       accumulators) {
    if (accumulator->target_.Get() == &target) {
      return accumulator.Get();
    }
  }
  MutationObserverInterestGroup* const observers =
      MutationObserverInterestGroup::CreateForChildListMutation(target);
  if (!observers) {
    return nullptr;
  }
  auto* const accumulator =
      bindings::MakeGarbageCollected<ChildListMutationAccumulator>(&target,
                                                                   observers);
  accumulators.emplace_back(accumulator);
  return accumulator;
}

ChildListMutationAccumulator::ChildListMutationAccumulator(
    Node* target,
    MutationObserverInterestGroup* observers)
    : target_(target), observers_(observers) {}

void ChildListMutationAccumulator::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(target_);
  visitor->Trace(removed_nodes_);
  visitor->Trace(added_nodes_);
  visitor->Trace(previous_sibling_);
  visitor->Trace(next_sibling_);
  visitor->Trace(last_added_);
  visitor->Trace(observers_);
}

void ChildListMutationAccumulator::LeaveMutationScope() {
  CHECK_GT(mutation_scopes_, 0u);
  if (--mutation_scopes_) {
    return;
  }
  if (!IsEmpty()) {
    EnqueueMutationRecord();
  }
  std::erase_if(
      GetAccumulators(),
      [this](
          const cppgc::Persistent<ChildListMutationAccumulator>& accumulator) {
        return accumulator.Get() == this;
      });
}

bool ChildListMutationAccumulator::IsAddedNodeInOrder(Node& child) const {
  return IsEmpty() || (last_added_.Get() == child.PreviousSibling() &&
                       next_sibling_.Get() == child.NextSibling());
}

void ChildListMutationAccumulator::ChildAdded(Node& child) {
  if (!IsAddedNodeInOrder(child)) {
    EnqueueMutationRecord();
  }
  if (IsEmpty()) {
    previous_sibling_ = child.PreviousSibling();
    next_sibling_ = child.NextSibling();
  }
  last_added_ = &child;
  added_nodes_.push_back(&child);
}

bool ChildListMutationAccumulator::IsRemovedNodeInOrder(Node& child) const {
  return IsEmpty() || next_sibling_.Get() == &child;
}

void ChildListMutationAccumulator::WillRemoveChild(Node& child) {
  if (!added_nodes_.empty() || !IsRemovedNodeInOrder(child)) {
    EnqueueMutationRecord();
  }
  if (IsEmpty()) {
    previous_sibling_ = child.PreviousSibling();
    next_sibling_ = child.NextSibling();
    last_added_ = child.PreviousSibling();
  } else {
    next_sibling_ = child.NextSibling();
  }
  removed_nodes_.push_back(&child);
}

void ChildListMutationAccumulator::EnqueueMutationRecord() {
  CHECK(!IsEmpty());
  NodeList* const added = NodeList::CreateStatic(added_nodes_.ToStdVector());
  const cppgc::Persistent<NodeList> held_added(added);
  NodeList* const removed =
      NodeList::CreateStatic(removed_nodes_.ToStdVector());
  const cppgc::Persistent<NodeList> held_removed(removed);
  MutationRecord* const record = MutationRecord::CreateChildList(
      target_.Get(), added, removed, previous_sibling_.Get(),
      next_sibling_.Get());
  added_nodes_.clear();
  removed_nodes_.clear();
  previous_sibling_ = nullptr;
  next_sibling_ = nullptr;
  last_added_ = nullptr;
  observers_->EnqueueMutationRecord(record);
}

ChildListMutationScope::ChildListMutationScope(Node& target)
    : accumulator_(ChildListMutationAccumulator::GetOrCreate(target)) {
  if (accumulator_) {
    accumulator_->EnterMutationScope();
  }
}

ChildListMutationScope::~ChildListMutationScope() {
  if (accumulator_) {
    accumulator_->LeaveMutationScope();
  }
}

void ChildListMutationScope::ChildAdded(Node& child) {
  if (accumulator_) {
    accumulator_->ChildAdded(child);
  }
}

void ChildListMutationScope::WillRemoveChild(Node& child) {
  if (accumulator_) {
    accumulator_->WillRemoveChild(child);
  }
}

}  // namespace mitto
