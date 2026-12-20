// Copyright (C) 2005, 2006, 2007, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2011, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Levin <levin@chromium.org>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// A map from strings in the order of Blink's hash table, WTF's
// HashMap<String, Value>, which a page sees where Blink walks one for it. The
// order is that of the keys' hashes, not of their insertion: open addressing
// with a triangular probe from Blink's hash of the key, a table that starts at
// 8 buckets, doubles when half full and halves when a sixth full, and buckets
// that a removal leaves deleted until the next rehash. A copy has the buckets
// of what it copies, as WTF's has.
//
// Upstream: third_party/blink/renderer/platform/wtf/hash_map.h
// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h

#ifndef MITTO_STRING_HASH_MAP_H_
#define MITTO_STRING_HASH_MAP_H_

#include <stddef.h>
#include <stdint.h>

#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mitto/string_hasher.h"

namespace mitto {

template <typename Value>
class StringHashMap {
 public:
  struct Entry {
    std::u16string key;
    Value value;
  };

 private:
  struct Bucket {
    enum class State : uint8_t { kEmpty, kDeleted, kFull };
    State state = State::kEmpty;
    Entry entry;
  };
  using Table = std::vector<Bucket>;

 public:
  // Goes over the entries in the order of their buckets. A change of the map
  // makes it invalid.
  class const_iterator {
   public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = Entry;
    using difference_type = ptrdiff_t;
    using pointer = const Entry*;
    using reference = const Entry&;

    const_iterator() = default;

    reference operator*() const { return bucket_->entry; }
    pointer operator->() const { return &bucket_->entry; }
    const_iterator& operator++() {
      ++bucket_;
      SkipOthers();
      return *this;
    }
    const_iterator operator++(int) {
      const_iterator before = *this;
      ++*this;
      return before;
    }
    bool operator==(const const_iterator& other) const = default;

   private:
    friend class StringHashMap;

    const_iterator(Table::const_iterator bucket, Table::const_iterator end)
        : bucket_(bucket), end_(end) {
      SkipOthers();
    }

    void SkipOthers() {
      while (bucket_ != end_ && bucket_->state != Bucket::State::kFull) {
        ++bucket_;
      }
    }

    Table::const_iterator bucket_;
    Table::const_iterator end_;
  };

  size_t size() const { return key_count_; }
  bool empty() const { return key_count_ == 0; }
  const_iterator begin() const { return {table_.begin(), table_.end()}; }
  const_iterator end() const { return {table_.end(), table_.end()}; }

  // The value of `key`, or null.
  const Value* Find(std::u16string_view key) const {
    const size_t index = IndexOf(key);
    return index == kNone ? nullptr : &table_[index].entry.value;
  }
  Value* Find(std::u16string_view key) {
    return const_cast<Value*>(std::as_const(*this).Find(key));
  }

  // HashMap::Set(): a key that is there keeps its bucket.
  void Set(std::u16string key, Value value) {
    const size_t index = IndexOf(key);
    if (index == kNone) {
      Insert(std::move(key), std::move(value));
    } else {
      table_[index].entry.value = std::move(value);
    }
  }

  // Adds `key`, which the map does not hold, as Set() would, without looking
  // for it first.
  void Insert(std::u16string key, Value value) {
    if (table_.empty()) {
      Expand();
    }
    // HashTable::insert(): the probe goes on to an empty bucket, and the last
    // deleted bucket on the way takes the key, if there was one.
    Probe probe(key, table_.size());
    size_t deleted = kNone;
    for (; table_[probe.index()].state != Bucket::State::kEmpty; probe.Next()) {
      if (table_[probe.index()].state == Bucket::State::kDeleted) {
        deleted = probe.index();
      }
    }
    if (deleted != kNone) {
      --deleted_count_;
    }
    table_[deleted == kNone ? probe.index() : deleted] =
        Bucket{.state = Bucket::State::kFull,
               .entry = {.key = std::move(key), .value = std::move(value)}};
    ++key_count_;
    if ((key_count_ + deleted_count_) * kMaxLoad >= table_.size()) {
      Expand();
    }
  }

  // Returns false if there was no such key.
  bool Erase(std::u16string_view key) {
    const size_t index = IndexOf(key);
    if (index == kNone) {
      return false;
    }
    EraseAt(index);
    return true;
  }

  // HashMap::Take(): removes `key` and gives its value, or nullopt if there was
  // no such key.
  std::optional<Value> Take(std::u16string_view key) {
    const size_t index = IndexOf(key);
    if (index == kNone) {
      return std::nullopt;
    }
    std::optional<Value> value(std::move(table_[index].entry.value));
    EraseAt(index);
    return value;
  }

  void Clear() {
    table_.clear();
    key_count_ = 0;
    deleted_count_ = 0;
  }

 private:
  // The smallest table, and the loads at which one grows and shrinks.
  static constexpr size_t kMinimumTableSize = 8;
  static constexpr size_t kMaxLoad = 2;
  static constexpr size_t kMinLoad = 6;

  static constexpr size_t kNone = static_cast<size_t>(-1);

  // The buckets in which a key may be, in a table of `size`, a power of two.
  class Probe {
   public:
    Probe(std::u16string_view key, size_t size)
        : mask_(size - 1), index_(HashWideString24(key) & mask_) {}

    size_t index() const { return index_; }
    void Next() { index_ = (index_ + ++count_) & mask_; }

   private:
    const size_t mask_;
    size_t index_;
    size_t count_ = 0;
  };

  size_t IndexOf(std::u16string_view key) const {
    if (table_.empty()) {
      return kNone;
    }
    for (Probe probe(key, table_.size());; probe.Next()) {
      const Bucket& bucket = table_[probe.index()];
      if (bucket.state == Bucket::State::kEmpty) {
        return kNone;
      }
      if (bucket.state == Bucket::State::kFull && bucket.entry.key == key) {
        return probe.index();
      }
    }
  }

  void EraseAt(size_t index) {
    table_[index] = Bucket{.state = Bucket::State::kDeleted, .entry = {}};
    ++deleted_count_;
    --key_count_;
    if (key_count_ * kMinLoad < table_.size() &&
        table_.size() > kMinimumTableSize) {
      Rehash(table_.size() / 2);
    }
  }

  void Expand() {
    if (table_.empty()) {
      Rehash(kMinimumTableSize);
    } else if (key_count_ * kMinLoad < table_.size() * 2) {
      // Mostly deleted buckets: a rehash in place clears them.
      Rehash(table_.size());
    } else {
      Rehash(table_.size() * 2);
    }
  }

  void Rehash(size_t new_table_size) {
    Table new_table(new_table_size);
    // In the order of the old table's buckets, each into the first empty bucket
    // on its probe.
    for (Bucket& bucket : table_) {
      if (bucket.state != Bucket::State::kFull) {
        continue;
      }
      Probe probe(bucket.entry.key, new_table_size);
      while (new_table[probe.index()].state != Bucket::State::kEmpty) {
        probe.Next();
      }
      new_table[probe.index()] = std::move(bucket);
    }
    table_ = std::move(new_table);
    deleted_count_ = 0;
  }

  Table table_;
  size_t key_count_ = 0;
  size_t deleted_count_ = 0;
};

}  // namespace mitto

#endif  // MITTO_STRING_HASH_MAP_H_
