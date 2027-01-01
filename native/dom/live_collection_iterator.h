// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A collection that a page may change while it iterates, as Blink keeps a
// Highlight's ranges and a HighlightRegistry's entries: a list linked in the
// order of its entries, which its owner finds by a hash index, as Blink's
// HeapLinkedHashSet does, so that adding, finding and deleting an entry take
// constant time. Each iterator keeps the entry it gave last, as Blink's
// LiveCollectionIterator does, so the next is the one after it as the list
// stands then: an entry added meanwhile comes in its turn, the deletion of the
// entry it gave last moves it to the entry before, clear() moves it to the
// start, and an iterator that has run out stays done.
//
// Upstream: third_party/blink/renderer/core/dom/live_collection_iterator.h

#ifndef MITTO_DOM_LIVE_COLLECTION_ITERATOR_H_
#define MITTO_DOM_LIVE_COLLECTION_ITERATOR_H_

#include <stddef.h>

#include <algorithm>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// An iterator over a LiveList of `Node`s, each of which has the Members
// `previous` and `next` that the list links.
template <typename Node>
class LiveCollectionIterator final
    : public cppgc::GarbageCollected<LiveCollectionIterator<Node>> {
 public:
  // The entry after the one given last, from the list whose first entry is
  // `head`, or null once there is none, and null from then on.
  Node* AdvanceAndGetNext(Node* head) {
    if (finished_) {
      return nullptr;
    }
    Node* const next = last_returned_ ? last_returned_->next.Get() : head;
    if (!next) {
      finished_ = true;
      return nullptr;
    }
    last_returned_ = next;
    return next;
  }

  // Before `node` leaves the list.
  void WillRemoveEntry(const Node* node) {
    if (last_returned_.Get() == node) {
      last_returned_ = node->previous;
    }
  }

  // Before the list is cleared.
  void WillClear() { last_returned_ = nullptr; }

  // Whether it has run out, so that the list need not tell it of its changes
  // any more, as Blink's takes it out of its active iterators. It keeps the
  // entry it gave last, as Blink's does.
  bool IsFinished() const { return finished_; }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(last_returned_); }

 private:
  cppgc::Member<Node> last_returned_;
  bool finished_ = false;
};

// The list, which its owner holds and traces.
template <typename Node>
class LiveList {
  CPPGC_DISALLOW_NEW();

 public:
  LiveList() = default;
  LiveList(const LiveList&) = delete;
  LiveList& operator=(const LiveList&) = delete;
  ~LiveList() = default;

  Node* head() const { return head_.Get(); }
  size_t size() const { return size_; }

  void Append(Node* node) {
    node->previous = tail_;
    node->next = nullptr;
    if (tail_) {
      tail_->next = node;
    } else {
      head_ = node;
    }
    tail_ = node;
    ++size_;
  }

  // Takes `node`, which the list holds, out of it.
  void Remove(Node* node) {
    PruneIterators();
    for (size_t i = 0; i < iterators_.size(); ++i) {
      iterators_[i]->WillRemoveEntry(node);
    }
    if (node->previous) {
      node->previous->next = node->next;
    } else {
      head_ = node->next;
    }
    if (node->next) {
      node->next->previous = node->previous;
    } else {
      tail_ = node->previous;
    }
    node->previous = nullptr;
    node->next = nullptr;
    --size_;
  }

  void Clear() {
    PruneIterators();
    for (size_t i = 0; i < iterators_.size(); ++i) {
      iterators_[i]->WillClear();
    }
    // Unlinked, so that an iterator that has run out keeps only the entry it
    // gave last, as Blink's does, not the entries linked to it.
    Node* node = head_.Get();
    while (node) {
      Node* const next = node->next.Get();
      node->previous = nullptr;
      node->next = nullptr;
      node = next;
    }
    head_ = nullptr;
    tail_ = nullptr;
    size_ = 0;
  }

  // An iterator from the first entry, which the list tells of its changes
  // while the collector keeps it and it has not run out.
  LiveCollectionIterator<Node>* CreateIterator() {
    LiveCollectionIterator<Node>* const iterator =
        bindings::MakeGarbageCollected<LiveCollectionIterator<Node>>();
    // Pruned once there are twice as many as were left the last time, so
    // that a page that keeps many iterators makes each in constant time.
    if (iterators_.size() >= prune_iterators_at_) {
      PruneIterators();
      prune_iterators_at_ = std::max<size_t>(16, iterators_.size() * 2);
    }
    iterators_.push_back(iterator);
    return iterator;
  }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(head_);
    visitor->Trace(tail_);
    visitor->Trace(iterators_);
  }

 private:
  // Leaves out the iterators that the collector took and those that have run
  // out, which a change does not concern.
  void PruneIterators() {
    iterators_.EraseIf([](const LiveCollectionIterator<Node>* iterator) {
      return !iterator || iterator->IsFinished();
    });
  }

  cppgc::Member<Node> head_;
  cppgc::Member<Node> tail_;
  size_t size_ = 0;
  WeakHeapVector<LiveCollectionIterator<Node>> iterators_;
  // When CreateIterator() next prunes `iterators_`.
  size_t prune_iterators_at_ = 16;
};

}  // namespace mitto

#endif  // MITTO_DOM_LIVE_COLLECTION_ITERATOR_H_
