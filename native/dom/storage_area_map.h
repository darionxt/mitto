// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A Page's copy of a storage area, as Blink's StorageAreaMap keeps it: the keys
// and values, the quota that a write may not take the area past, and the order
// of key(), which is the order of Blink's hash table (string_hash_map.h), not
// of insertion.
//
// Upstream: third_party/blink/renderer/modules/storage/storage_area_map.cc

#ifndef MITTO_DOM_STORAGE_AREA_MAP_H_
#define MITTO_DOM_STORAGE_AREA_MAP_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/string_hash_map.h"

namespace mitto {

class StorageAreaMap {
 public:
  // `quota` in bytes, two for each character of keys and values.
  explicit StorageAreaMap(size_t quota);

  StorageAreaMap(const StorageAreaMap&) = delete;
  StorageAreaMap& operator=(const StorageAreaMap&) = delete;

  ~StorageAreaMap();

  unsigned GetLength() const { return items_.size(); }
  // The key at `index`, in the hash table's order, if there is one.
  std::optional<std::u16string> GetKey(unsigned index) const;
  std::optional<std::u16string> GetItem(const std::u16string& key) const;

  // Returns false if the quota would be exceeded. A write that does not grow
  // the area is never refused. `old_value`, if not null, gets the value before.
  bool SetItem(const std::u16string& key,
               const std::u16string& value,
               std::optional<std::u16string>* old_value);
  void SetItemIgnoringQuota(const std::u16string& key,
                            const std::u16string& value);
  // Returns false if there was no such item.
  bool RemoveItem(const std::u16string& key,
                  std::optional<std::u16string>* old_value);

  size_t quota_used() const { return quota_used_; }

 private:
  using Items = StringHashMap<std::u16string>;

  bool SetItemInternal(const std::u16string& key,
                       const std::u16string& value,
                       std::optional<std::u16string>* old_value,
                       bool check_quota);

  Items items_;

  // GetKey() walks from the last index it gave, as Blink's map keeps an
  // iterator, so that a loop over key() is not quadratic. There is none after
  // a change.
  mutable unsigned last_key_index_ = 0;
  mutable std::optional<Items::const_iterator> last_key_;

  size_t quota_used_ = 0;
  const size_t quota_;
};

}  // namespace mitto

#endif  // MITTO_DOM_STORAGE_AREA_MAP_H_
