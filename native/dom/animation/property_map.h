// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// A map from properties that goes through them as a WTF HashMap from their
// PropertyHandles does, which a page sees: getKeyframes() lists properties in
// that order, and transitions that start together fire their events in it.
//
// Upstream: third_party/blink/renderer/core/animation/property_handle.cc
// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h

#ifndef MITTO_DOM_ANIMATION_PROPERTY_MAP_H_
#define MITTO_DOM_ANIMATION_PROPERTY_MAP_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "mitto/css/css_property.h"

namespace mitto {

// PropertyHandle::GetHash()
uint32_t HashOfProperty(const CssPropertyName& name);

template <typename T>
class PropertyMap {
 public:
  struct Entry {
    CssPropertyName name;
    T value;
  };

  bool empty() const { return size_ == 0; }

  bool Contains(const CssPropertyName& name) const {
    return !buckets_.empty() && buckets_[IndexOf(name)].entry;
  }

  // Takes the place of the value that is there.
  void Set(Entry entry) {
    if (buckets_.empty()) {
      buckets_.resize(kMinimumBuckets);
    }
    Bucket& bucket = buckets_[IndexOf(entry.name)];
    const bool is_new = !bucket.entry;
    bucket.entry = std::move(entry);
    if (!is_new) {
      return;
    }
    ++size_;
    if (std::exchange(bucket.was_erased, false)) {
      --erased_count_;
    }
    // HashTable::ShouldExpand() and MustRehashInPlace()
    if ((size_ + erased_count_) * kMaxLoad >= buckets_.size()) {
      Rehash(size_ * kMinLoad < buckets_.size() * 2 ? buckets_.size()
                                                    : buckets_.size() * 2);
    }
  }

  void Erase(const CssPropertyName& name) {
    if (buckets_.empty()) {
      return;
    }
    Bucket& bucket = buckets_[IndexOf(name)];
    if (!bucket.entry) {
      return;
    }
    bucket.entry.reset();
    bucket.was_erased = true;
    --size_;
    ++erased_count_;
    // HashTable::ShouldShrink()
    if (size_ * kMinLoad < buckets_.size() &&
        buckets_.size() > kMinimumBuckets) {
      Rehash(buckets_.size() / 2);
    }
  }

  // They hold until the map changes.
  std::vector<const Entry*> InOrder() const {
    std::vector<const Entry*> entries;
    entries.reserve(size_);
    for (const Bucket& bucket : buckets_) {
      if (bucket.entry) {
        entries.push_back(&*bucket.entry);
      }
    }
    return entries;
  }
  std::vector<Entry*> InOrder() {
    std::vector<Entry*> entries;
    entries.reserve(size_);
    for (Bucket& bucket : buckets_) {
      if (bucket.entry) {
        entries.push_back(&*bucket.entry);
      }
    }
    return entries;
  }

 private:
  struct Bucket {
    std::optional<Entry> entry;
    // Whether it had one, which a search for another name goes on past.
    bool was_erased = false;
  };

  // KeyTraits::kMinimumTableSize, and the bounds of HashTable.
  static constexpr size_t kMinimumBuckets = 8;
  static constexpr size_t kMaxLoad = 2;
  static constexpr size_t kMinLoad = 6;

  // Of the bucket that has `name`, or else that it goes in.
  size_t IndexOf(const CssPropertyName& name) const {
    const size_t mask = buckets_.size() - 1;
    std::optional<size_t> erased;
    size_t index = HashOfProperty(name) & mask;
    for (size_t probe_count = 1;; ++probe_count) {
      const Bucket& bucket = buckets_[index];
      if (bucket.was_erased) {
        erased = index;
      } else if (!bucket.entry) {
        return erased.value_or(index);
      } else if (bucket.entry->name == name) {
        return index;
      }
      index = (index + probe_count) & mask;
    }
  }

  void Rehash(size_t bucket_count) {
    std::vector<Bucket> old(bucket_count);
    old.swap(buckets_);
    erased_count_ = 0;
    for (Bucket& bucket : old) {
      if (bucket.entry) {
        const size_t index = IndexOf(bucket.entry->name);
        buckets_[index].entry = std::move(bucket.entry);
      }
    }
  }

  // Of a power of two.
  std::vector<Bucket> buckets_;
  size_t size_ = 0;
  size_t erased_count_ = 0;
};

using PropertySet = PropertyMap<std::monostate>;

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_PROPERTY_MAP_H_
