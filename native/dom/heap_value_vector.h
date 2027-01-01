// A list of values that hold objects of the C++ heap, such as a fragment with
// its offset, as Blink's HeapVector keeps them. Its buffer is on that heap too,
// for the reason heap_vector.h gives. Unlike a HeapVector it has any value that
// the visitor can trace, hands the values out by reference, and can be copied.
//
// The list itself is on the stack or in an object on the heap, which traces it.
// A copy has a buffer of its own.

#ifndef MITTO_DOM_HEAP_VALUE_VECTOR_H_
#define MITTO_DOM_HEAP_VALUE_VECTOR_H_

#include <stddef.h>

#include <algorithm>
#include <concepts>
#include <iterator>
#include <new>
#include <utility>

#include "base/check_op.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "v8/include/cppgc/allocation.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-cppgc.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// `T` has a default value, which fills the room a list does not use yet.
template <typename T>
  requires std::default_initializable<T> && std::copyable<T>
class HeapValueVector {
  CPPGC_DISALLOW_NEW();

 public:
  using value_type = T;
  using iterator = typename base::span<T>::iterator;
  using const_iterator = typename base::span<const T>::iterator;

  HeapValueVector() = default;
  HeapValueVector(const HeapValueVector& other) { AssignFrom(other); }
  HeapValueVector(HeapValueVector&& other)
      : buffer_(std::exchange(other.buffer_, nullptr)),
        size_(std::exchange(other.size_, 0)) {}
  HeapValueVector& operator=(const HeapValueVector& other) {
    if (this != &other) {
      clear();
      AssignFrom(other);
    }
    return *this;
  }
  HeapValueVector& operator=(HeapValueVector&& other) {
    buffer_ = std::exchange(other.buffer_, nullptr);
    size_ = std::exchange(other.size_, 0);
    return *this;
  }
  ~HeapValueVector() = default;

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(buffer_); }

  size_t size() const { return size_; }
  bool empty() const { return size_ == 0; }

  base::span<T> AsSpan() {
    return buffer_ ? buffer_->items().first(size_) : base::span<T>();
  }
  base::span<const T> AsSpan() const {
    return buffer_ ? base::span<const T>(buffer_->items().first(size_))
                   : base::span<const T>();
  }

  iterator begin() { return AsSpan().begin(); }
  iterator end() { return AsSpan().end(); }
  const_iterator begin() const { return AsSpan().begin(); }
  const_iterator end() const { return AsSpan().end(); }

  T& operator[](size_t index) { return AsSpan()[index]; }
  const T& operator[](size_t index) const { return AsSpan()[index]; }
  T& front() { return AsSpan().front(); }
  const T& front() const { return AsSpan().front(); }
  T& back() { return AsSpan().back(); }
  const T& back() const { return AsSpan().back(); }

  void reserve(size_t capacity) {
    const size_t old_capacity = buffer_ ? buffer_->capacity() : 0;
    if (capacity > old_capacity) {
      // Grows by half at least, so a list that grows item by item does not
      // copy itself each time.
      Reallocate(std::max(capacity, old_capacity + old_capacity / 2 + 4));
    }
  }

  // The item is taken by value, as it may be one of this list's own.
  void push_back(T item) {
    reserve(size_ + 1);
    buffer_->items()[size_] = std::move(item);
    ++size_;
  }

  template <typename... Args>
  T& emplace_back(Args&&... args) {
    push_back(T(std::forward<Args>(args)...));
    return back();
  }

  void pop_back() {
    CHECK_GT(size_, 0u);
    buffer_->items()[--size_] = T();
  }

  void insert(size_t index, T item) {
    CHECK_LE(index, size_);
    push_back(std::move(item));
    std::rotate(begin() + index, end() - 1, end());
  }

  // Adds the items of another list at the end of this one.
  void Append(const HeapValueVector& other) {
    CHECK_NE(this, &other);
    reserve(size_ + other.size_);
    for (const T& item : other) {
      push_back(item);
    }
  }

  void EraseAt(size_t index) {
    CHECK_LT(index, size_);
    std::move(begin() + index + 1, end(), begin() + index);
    pop_back();
  }

  // Takes out those that `remove` says so of.
  template <typename Predicate>
  void EraseIf(Predicate remove) {
    resize(std::remove_if(begin(), end(), remove) - begin());
  }

  void resize(size_t size) {
    reserve(size);
    while (size_ > size) {
      pop_back();
    }
    size_ = size;
  }

  void clear() {
    buffer_ = nullptr;
    size_ = 0;
  }

 private:
  // A buffer of values after the object, as AdditionalBytes gives room for.
  class Buffer final : public cppgc::GarbageCollected<Buffer> {
   public:
    explicit Buffer(size_t capacity) : capacity_(capacity) {
      for (size_t i = 0; i < capacity_; ++i) {
        // SAFETY: AdditionalBytes made room for `capacity_` values.
        new (UNSAFE_BUFFERS(data() + i)) T();
      }
    }
    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    ~Buffer()
      requires std::is_trivially_destructible_v<T>
    = default;
    ~Buffer() { std::ranges::destroy(items()); }

    void Trace(cppgc::Visitor* visitor) const {
      for (const T& item : items()) {
        visitor->Trace(item);
      }
    }

    size_t capacity() const { return capacity_; }
    base::span<T> items() const {
      // SAFETY: there are `capacity_` values.
      return UNSAFE_BUFFERS(base::span<T>(data(), capacity_));
    }

   private:
    T* data() const {
      // SAFETY: the values follow the object.
      return reinterpret_cast<T*>(UNSAFE_BUFFERS(
          reinterpret_cast<char*>(const_cast<Buffer*>(this)) + kItemsOffset));
    }

    size_t capacity_;
  };

  // Where the values start, as their type asks to be aligned.
  static constexpr size_t kItemsOffset =
      (sizeof(size_t) + alignof(T) - 1) / alignof(T) * alignof(T);
  static_assert(alignof(T) <= alignof(size_t));

  void AssignFrom(const HeapValueVector& other) {
    if (!other.empty()) {
      Reallocate(other.size_);
      std::ranges::copy(other.AsSpan(), buffer_->items().begin());
      size_ = other.size_;
    }
  }

  void Reallocate(size_t capacity) {
    Buffer* const buffer = cppgc::MakeGarbageCollected<Buffer>(
        v8::Isolate::GetCurrent()->GetCppHeap()->GetAllocationHandle(),
        cppgc::AdditionalBytes(capacity * sizeof(T)), capacity);
    if (buffer_) {
      std::ranges::move(AsSpan(), buffer->items().begin());
    }
    buffer_ = buffer;
  }

  cppgc::Member<Buffer> buffer_;
  size_t size_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_HEAP_VALUE_VECTOR_H_
