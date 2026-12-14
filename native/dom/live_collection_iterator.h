// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The place of an iterator in a collection that a page may change while it
// iterates, as Blink's LiveCollectionIterator keeps it for a Highlight's ranges
// and a HighlightRegistry's entries: the entry it gave last, so that the next
// is the one after it as the collection stands then. An entry added meanwhile
// comes in its turn, the deletion of the entry it gave last moves the place
// back to the entry before, and clear() moves it to the start, while an
// iterator that has run out stays done.
//
// Upstream: third_party/blink/renderer/core/dom/live_collection_iterator.h

#ifndef MITTO_DOM_LIVE_COLLECTION_ITERATOR_H_
#define MITTO_DOM_LIVE_COLLECTION_ITERATOR_H_

#include <stddef.h>

#include "base/notreached.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// Held by the object of an iteration source, which traces it.
template <typename EntryType>
class LiveCollectionIterator {
 public:
  LiveCollectionIterator() = default;
  LiveCollectionIterator(const LiveCollectionIterator&) = delete;
  LiveCollectionIterator& operator=(const LiveCollectionIterator&) = delete;
  ~LiveCollectionIterator() = default;

  // The entry after the one given last, or null once there is none, and null
  // from then on.
  EntryType* AdvanceAndGetNext(const HeapVector<EntryType>& collection) {
    if (finished_) {
      return nullptr;
    }
    size_t index = 0;
    if (last_returned_) {
      index = IndexOf(collection, last_returned_.Get()) + 1;
    }
    if (index >= collection.size()) {
      finished_ = true;
      return nullptr;
    }
    last_returned_ = collection[index];
    return last_returned_.Get();
  }

  // Before `entry` leaves the collection: if it is the one given last, the
  // place moves to the entry before it, so that the next is the one after it.
  void WillRemoveEntry(const EntryType* entry,
                       const HeapVector<EntryType>& collection) {
    if (last_returned_.Get() != entry) {
      return;
    }
    const size_t index = IndexOf(collection, entry);
    last_returned_ = index == 0 ? nullptr : collection[index - 1];
  }

  // Before the collection is cleared: the next is its first entry, so that
  // one added after it comes, unless the iterator has run out.
  void WillClear() { last_returned_ = nullptr; }

  // Whether it has run out, so that the collection need not tell it of its
  // changes any more, as Blink's takes it out of its active iterators.
  bool IsFinished() const { return finished_; }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(last_returned_); }

 private:
  static size_t IndexOf(const HeapVector<EntryType>& collection,
                        const EntryType* entry) {
    for (size_t i = 0; i < collection.size(); ++i) {
      if (collection[i] == entry) {
        return i;
      }
    }
    // The entry given last is in the collection until WillRemoveEntry() or
    // WillClear() moves the place, as Blink's CHECK has it.
    NOTREACHED();
  }

  cppgc::Member<EntryType> last_returned_;
  bool finished_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_LIVE_COLLECTION_ITERATOR_H_
