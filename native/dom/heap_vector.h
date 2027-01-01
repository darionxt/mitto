// A list of objects on the C++ heap whose buffer is on that heap too, as
// Blink's HeapVector keeps one. V8's collector traces objects on threads of its
// own while scripts run, which is safe for a Member in an object on the heap,
// but not for one in a std::vector's buffer, which the main thread can
// reallocate meanwhile (event_target.h). Each change that needs more room makes
// a larger buffer and leaves the old one to the collector.
//
// It lives in an object on the heap, which traces it. A WeakHeapVector holds
// its items weakly, as Blink's HeapVector of WeakMembers: an item that only it
// holds reads as null once the collector has taken it. A WeakHeapSet is a weak
// list that finds an item without a search.

#ifndef MITTO_DOM_HEAP_VECTOR_H_
#define MITTO_DOM_HEAP_VECTOR_H_

#include <stddef.h>

#include <algorithm>
#include <new>
#include <unordered_map>
#include <vector>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "mitto/dom/heap_value_vector.h"
#include "v8/include/cppgc/allocation.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

template <typename T, typename Item = cppgc::Member<T>>
class HeapVector {
  CPPGC_DISALLOW_NEW();

 public:
  HeapVector() = default;
  HeapVector(const HeapVector&) = delete;
  HeapVector& operator=(const HeapVector&) = delete;
  ~HeapVector() = default;

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(buffer_); }

  size_t size() const { return size_; }
  bool empty() const { return size_ == 0; }
  T* operator[](size_t index) const {
    CHECK_LT(index, size_);
    return buffer_->at(index);
  }

  void push_back(T* item) { insert(size_, item); }

  // The same in a weak list that may hold more items over time than live at
  // once: where the buffer is full, it first drops the places of those that the
  // collector took. It grows once more than half are in use, so that adding an
  // item costs little.
  void PushBackInPlaceOfGone(T* item) {
    if (buffer_ && size_ == buffer_->capacity()) {
      EraseIf([](const T* each) { return !each; });
      if (size_ > buffer_->capacity() / 2) {
        Reserve(buffer_->capacity() + 1);
      }
    }
    push_back(item);
  }

  void set(size_t index, T* item) {
    CHECK_LT(index, size_);
    buffer_->set(index, item);
  }

  T* back() const {
    CHECK_GT(size_, 0u);
    return buffer_->at(size_ - 1);
  }

  void pop_back() {
    CHECK_GT(size_, 0u);
    buffer_->set(--size_, nullptr);
  }

  void insert(size_t index, T* item) {
    CHECK_LE(index, size_);
    Reserve(size_ + 1);
    for (size_t i = size_; i > index; --i) {
      buffer_->set(i, buffer_->at(i - 1));
    }
    buffer_->set(index, item);
    ++size_;
  }

  void erase(size_t index) {
    CHECK_LT(index, size_);
    for (size_t i = index + 1; i < size_; ++i) {
      buffer_->set(i - 1, buffer_->at(i));
    }
    pop_back();
  }

  // Removes those for which `remove` is true, keeping the order of the rest.
  template <typename Predicate>
  void EraseIf(Predicate remove) {
    size_t kept = 0;
    for (size_t i = 0; i < size_; ++i) {
      T* const item = buffer_->at(i);
      if (!remove(item)) {
        buffer_->set(kept++, item);
      }
    }
    for (size_t i = kept; i < size_; ++i) {
      buffer_->set(i, nullptr);
    }
    size_ = kept;
  }

  void clear() {
    buffer_ = nullptr;
    size_ = 0;
  }

  // A copy whose buffer is on the C++ heap too, which holds each item, a weak
  // list's too, for as long as it is on the stack: for a loop that may change
  // this list, allocate or run script.
  HeapValueVector<cppgc::Member<T>> ToVector() const {
    HeapValueVector<cppgc::Member<T>> items;
    items.reserve(size_);
    for (size_t i = 0; i < size_; ++i) {
      items.push_back(buffer_->at(i));
    }
    return items;
  }

  // A copy that holds none of the items, since the collector does not look
  // into a std::vector's buffer: something else has to hold them, or nothing
  // may be allocated, until the last use of the copy.
  std::vector<T*> ToStdVector() const {
    CPPGC_PLUGIN_IGNORE("Each caller says what holds them.")
    std::vector<T*> items;
    items.reserve(size_);
    for (size_t i = 0; i < size_; ++i) {
      items.push_back(buffer_->at(i));
    }
    return items;
  }

 private:
  // A buffer of Members after the object, as AdditionalBytes gives room for.
  class Buffer final : public cppgc::GarbageCollected<Buffer> {
   public:
    explicit Buffer(size_t capacity) : capacity_(capacity) {
      for (size_t i = 0; i < capacity_; ++i) {
        // SAFETY: AdditionalBytes made room for `capacity_` Members.
        new (UNSAFE_BUFFERS(items() + i)) Item();
      }
    }

    void Trace(cppgc::Visitor* visitor) const {
      for (size_t i = 0; i < capacity_; ++i) {
        // SAFETY: there are `capacity_` Members.
        visitor->Trace(UNSAFE_BUFFERS(items()[i]));
      }
    }

    size_t capacity() const { return capacity_; }
    T* at(size_t index) const {
      CHECK_LT(index, capacity_);
      // SAFETY: checked against the capacity.
      return UNSAFE_BUFFERS(items()[index]).Get();
    }
    void set(size_t index, T* item) {
      CHECK_LT(index, capacity_);
      // SAFETY: checked against the capacity.
      UNSAFE_BUFFERS(items()[index]) = item;
    }

   private:
    Item* items() const {
      // SAFETY: the Members follow the object.
      return reinterpret_cast<Item*>(UNSAFE_BUFFERS(
          reinterpret_cast<char*>(const_cast<Buffer*>(this)) + sizeof(Buffer)));
    }

    const size_t capacity_;
  };

  void Reserve(size_t needed) {
    const size_t capacity = buffer_ ? buffer_->capacity() : 0;
    if (needed <= capacity) {
      return;
    }
    const size_t new_capacity = std::max<size_t>(needed, capacity * 2 + 4);
    Buffer* const larger = cppgc::MakeGarbageCollected<Buffer>(
        v8::Isolate::GetCurrent()->GetCppHeap()->GetAllocationHandle(),
        cppgc::AdditionalBytes(new_capacity * sizeof(Item)), new_capacity);
    for (size_t i = 0; i < size_; ++i) {
      larger->set(i, buffer_->at(i));
    }
    buffer_ = larger;
  }

  cppgc::Member<Buffer> buffer_;
  size_t size_ = 0;
};

template <typename T>
using WeakHeapVector = HeapVector<T, cppgc::WeakMember<T>>;

// Items held weakly, each there once, in the order in which they came. To add
// or take out one costs little however many there are, as in the hash sets that
// Blink has in its place, whose order is not fixed. The place of an item that
// was taken out or that the collector took reads as null.
template <typename T>
class WeakHeapSet {
  CPPGC_DISALLOW_NEW();

 public:
  WeakHeapSet() = default;
  WeakHeapSet(const WeakHeapSet&) = delete;
  WeakHeapSet& operator=(const WeakHeapSet&) = delete;
  ~WeakHeapSet() = default;

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(items_); }

  // The number of places. With none there is no item, but not the other way.
  size_t size() const { return items_.size(); }
  bool empty() const { return items_.empty(); }
  T* operator[](size_t index) const { return items_[index]; }

  void insert(T* item) {
    const auto found = indexes_.find(item);
    // Something else may have been at the address before.
    if (found != indexes_.end() && items_[found->second] == item) {
      return;
    }
    const size_t old_size = items_.size();
    items_.PushBackInPlaceOfGone(item);
    if (items_.size() == old_size + 1) {
      indexes_.insert_or_assign(item, old_size);
      return;
    }
    // It has dropped places, so the others have moved.
    indexes_.clear();
    for (size_t i = 0; i < items_.size(); ++i) {
      if (const T* const each = items_[i]) {
        indexes_.emplace(each, i);
      }
    }
  }

  void erase(const T* item) {
    const auto found = indexes_.find(item);
    if (found == indexes_.end()) {
      return;
    }
    if (items_[found->second] == item) {
      items_.set(found->second, nullptr);
    }
    indexes_.erase(found);
  }

  // As HeapVector's.
  HeapValueVector<cppgc::Member<T>> ToVector() const {
    return items_.ToVector();
  }

 private:
  WeakHeapVector<T> items_;
  // Where each is in `items_`. An address says nothing about what is there now,
  // so the item has to be compared.
  std::unordered_map<const void*, size_t> indexes_;
};

}  // namespace mitto

#endif  // MITTO_DOM_HEAP_VECTOR_H_
