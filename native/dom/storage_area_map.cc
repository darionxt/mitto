// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/storage_area_map.h"

#include <utility>

#include "base/check_op.h"

namespace mitto {

namespace {

// For quota purposes, each character counts as 2 bytes.
size_t QuotaForString(const std::u16string& s) {
  return s.size() * sizeof(char16_t);
}

}  // namespace

StorageAreaMap::StorageAreaMap(size_t quota) : quota_(quota) {}

StorageAreaMap::~StorageAreaMap() = default;

std::optional<std::u16string> StorageAreaMap::GetKey(unsigned index) const {
  if (index >= GetLength()) {
    return std::nullopt;
  }
  // From the start, or on from the last index given, whichever is nearer
  // without going back.
  if (!last_key_ || index < last_key_index_) {
    last_key_index_ = 0;
    last_key_ = items_.begin();
  }
  for (; last_key_index_ < index; ++last_key_index_) {
    ++*last_key_;
  }
  return (*last_key_)->key;
}

std::optional<std::u16string> StorageAreaMap::GetItem(
    const std::u16string& key) const {
  const std::u16string* const value = items_.Find(key);
  return value ? std::optional(*value) : std::nullopt;
}

bool StorageAreaMap::SetItem(const std::u16string& key,
                             const std::u16string& value,
                             std::optional<std::u16string>* old_value) {
  return SetItemInternal(key, value, old_value, /*check_quota=*/true);
}

void StorageAreaMap::SetItemIgnoringQuota(const std::u16string& key,
                                          const std::u16string& value) {
  SetItemInternal(key, value, nullptr, /*check_quota=*/false);
}

bool StorageAreaMap::RemoveItem(const std::u16string& key,
                                std::optional<std::u16string>* old_value) {
  std::optional<std::u16string> value = items_.Take(key);
  if (!value) {
    return false;
  }
  last_key_.reset();
  quota_used_ -= QuotaForString(key) + QuotaForString(*value);
  if (old_value) {
    *old_value = std::move(value);
  }
  return true;
}

bool StorageAreaMap::SetItemInternal(const std::u16string& key,
                                     const std::u16string& value,
                                     std::optional<std::u16string>* old_value,
                                     bool check_quota) {
  std::u16string* const present = items_.Find(key);
  size_t old_item_size = 0;
  if (present) {
    old_item_size = QuotaForString(key) + QuotaForString(*present);
    if (old_value) {
      *old_value = *present;
    }
  }
  DCHECK_GE(quota_used_, old_item_size);
  const size_t new_item_size = QuotaForString(key) + QuotaForString(value);
  const size_t new_quota_used = quota_used_ - old_item_size + new_item_size;
  // Only a write that grows the area is checked, so that an area over its
  // quota can still shrink.
  if (check_quota && new_item_size > old_item_size && new_quota_used > quota_) {
    return false;
  }
  last_key_.reset();
  // HashMap::Set(): a key that is there keeps its bucket.
  if (present) {
    // A new string, as WTF's would be: the old one's buffer goes with it.
    *present = std::u16string(value);
  } else {
    items_.Insert(key, value);
  }
  quota_used_ = new_quota_used;
  return true;
}

}  // namespace mitto
