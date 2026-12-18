// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/platform/wtf/text/text_offset_map.cc

#include "mitto/text/text_offset_map.h"

#include <stddef.h>

#include "base/check.h"
#include "base/check_op.h"
#include "base/numerics/safe_conversions.h"

namespace mitto::text {

TextOffsetMap::TextOffsetMap() = default;

TextOffsetMap::TextOffsetMap(uint32_t length1,
                             const TextOffsetMap& map12,
                             uint32_t length2,
                             const TextOffsetMap& map23,
                             uint32_t length3) {
  if (map12.IsEmpty()) {
    entries_ = map23.entries_;
    return;
  }
  if (map23.IsEmpty()) {
    entries_ = map12.entries_;
    return;
  }

  const std::vector<uint32_t> length_map12 =
      map12.CreateLengthMap(length1, length2);
  std::vector<uint32_t> length_map = map23.CreateLengthMap(length2, length3);
  size_t index12 = 0;
  for (size_t index23 = 0; index23 < length_map.size(); ++index23) {
    const uint32_t length = length_map[index23];
    const bool is_starting_at_middle = length > 0 && length_map12[index12] == 0;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < length; ++i) {
      sum += length_map12[index12++];
    }
    length_map[index23] = sum;
    if (is_starting_at_middle) {
      length_map[index23] = 0;
      length_map[index23 - 1] += sum;
    }
  }

  uint32_t source_index = 0;
  for (size_t target_index = 0; target_index < length_map.size();
       ++target_index) {
    const uint32_t source_length = length_map[target_index];
    source_index += source_length;
    uint32_t target_length = 1;
    if (source_length == 1) {
      while (target_index + 1 < length_map.size() &&
             length_map[target_index + 1] == 0) {
        ++target_index;
        ++target_length;
      }
    }
    if (source_length != target_length) {
      Append(source_index, base::checked_cast<uint32_t>(target_index + 1));
    }
  }
}

TextOffsetMap::TextOffsetMap(const TextOffsetMap&) = default;
TextOffsetMap& TextOffsetMap::operator=(const TextOffsetMap&) = default;
TextOffsetMap::TextOffsetMap(TextOffsetMap&&) = default;
TextOffsetMap& TextOffsetMap::operator=(TextOffsetMap&&) = default;
TextOffsetMap::~TextOffsetMap() = default;

void TextOffsetMap::Append(uint32_t source, uint32_t target) {
  CHECK(IsEmpty() ||
        (source >= entries_.back().source && target >= entries_.back().target));
  entries_.push_back({.source = source, .target = target});
}

void TextOffsetMap::Append(const icu::Edits& edits) {
  DCHECK(IsEmpty());

  UErrorCode status = U_ZERO_ERROR;
  icu::Edits::Iterator edit = edits.getFineChangesIterator();
  while (edit.next(status)) {
    if (!edit.hasChange() || edit.oldLength() == edit.newLength()) {
      continue;
    }
    Append(base::checked_cast<uint32_t>(edit.sourceIndex() + edit.oldLength()),
           base::checked_cast<uint32_t>(edit.destinationIndex() +
                                        edit.newLength()));
  }
  DCHECK(U_SUCCESS(status));
}

// Convert this TextOffsetMap to a form we can split easily.
std::vector<uint32_t> TextOffsetMap::CreateLengthMap(
    uint32_t old_length,
    uint32_t new_length) const {
  std::vector<uint32_t> map;
  if (IsEmpty()) {
    return map;
  }
  map.reserve(new_length);
  uint32_t old_offset = 0;
  uint32_t new_offset = 0;
  for (const Entry& entry : entries_) {
    const uint32_t old_chunk_length = entry.source - old_offset;
    const uint32_t new_chunk_length = entry.target - new_offset;
    if (old_chunk_length < new_chunk_length) {
      map.insert(map.end(), old_chunk_length, 1);
      map.insert(map.end(), new_chunk_length - old_chunk_length, 0);
    } else if (old_chunk_length > new_chunk_length) {
      CHECK_GE(new_chunk_length, 1u);
      map.insert(map.end(), new_chunk_length - 1, 1);
      map.push_back(1 + (old_chunk_length - new_chunk_length));
    } else {
      map.insert(map.end(), new_chunk_length, 1);
    }
    old_offset = entry.source;
    new_offset = entry.target;
  }
  DCHECK_EQ(old_length - old_offset, new_length - new_offset);
  map.resize(new_length, 1);
  return map;
}

uint32_t TextOffsetMap::MapOffset(uint32_t offset) const {
  const Entry* last_entry = nullptr;
  for (const Entry& entry : entries_) {
    if (entry.source > offset) {
      break;
    }
    last_entry = &entry;
  }
  return last_entry ? offset + last_entry->target - last_entry->source : offset;
}

uint32_t TextOffsetMap::InverseMapOffset(uint32_t offset) const {
  const Entry* last_entry = nullptr;
  for (const Entry& entry : entries_) {
    if (entry.target > offset) {
      break;
    }
    last_entry = &entry;
  }
  return last_entry ? offset + last_entry->source - last_entry->target : offset;
}

}  // namespace mitto::text
