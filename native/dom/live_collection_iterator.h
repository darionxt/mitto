// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The place of an iterator in a collection that a page may change while it
// iterates, as Blink's LiveCollectionIterator keeps it for a Highlight's ranges
// and a HighlightRegistry's entries: the next entry is the one after the entry
// it gave last, as the collection stands then. An entry added meanwhile comes
// in its turn, the deletion of the entry it gave last, or of one before it,
// goes on from the entry after it, clear() goes on from the first entry added
// after it, and an iterator that has run out stays done. Blink finds the entry
// it gave last in its linked hash set; the collections here are vectors that
// add only at their end, so the place is the index of the next entry, which
// each deletion before it moves back.
//
// Upstream: third_party/blink/renderer/core/dom/live_collection_iterator.h

#ifndef MITTO_DOM_LIVE_COLLECTION_ITERATOR_H_
#define MITTO_DOM_LIVE_COLLECTION_ITERATOR_H_

#include <stddef.h>

#include "mitto/dom/heap_vector.h"

namespace mitto {

class LiveCollectionIterator {
 public:
  LiveCollectionIterator() = default;
  LiveCollectionIterator(const LiveCollectionIterator&) = delete;
  LiveCollectionIterator& operator=(const LiveCollectionIterator&) = delete;
  ~LiveCollectionIterator() = default;

  // The next entry of `collection`, or null once there is none, and null from
  // then on.
  template <typename EntryType>
  EntryType* AdvanceAndGetNext(const HeapVector<EntryType>& collection) {
    if (finished_) {
      return nullptr;
    }
    if (next_ >= collection.size()) {
      finished_ = true;
      return nullptr;
    }
    return collection[next_++];
  }

  // Before the entry at `index` leaves the collection.
  void WillRemoveEntryAt(size_t index) {
    if (index < next_) {
      --next_;
    }
  }

  // Before the collection is cleared.
  void WillClear() { next_ = 0; }

  // Whether it has run out, so that the collection need not tell it of its
  // changes any more, as Blink's takes it out of its active iterators.
  bool IsFinished() const { return finished_; }

 private:
  size_t next_ = 0;
  bool finished_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_LIVE_COLLECTION_ITERATOR_H_
