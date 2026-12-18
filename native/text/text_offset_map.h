// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the characters of a text went that a change of it made longer or
// shorter.
//
// Upstream: third_party/blink/renderer/platform/wtf/text/text_offset_map.h

#ifndef MITTO_TEXT_TEXT_OFFSET_MAP_H_
#define MITTO_TEXT_TEXT_OFFSET_MAP_H_

#include <stdint.h>

#include <vector>

#include "third_party/icu/source/common/unicode/edits.h"

namespace mitto::text {

// Represents a mapping of text offset when |CaseMap| changes the length of the
// input string. Similar to [icu::Edits], but tracks only when the length
// changes.
//
// For example, when a character is inserted at offset 3, this map has an entry
// {3, 4}, meaning the offset 3 of the source becomes 4 in the result. When a
// character is removed at offset 3, an entry {4, 3} is created.
//
// [icu::Edits]: http://icu-project.org/apiref/icu4c/classicu_1_1Edits.html
class TextOffsetMap {
 public:
  struct Entry {
    bool operator==(const Entry& other) const = default;

    uint32_t source = 0;
    uint32_t target = 0;
  };

  // Create an empty TextOffsetMap instance.
  TextOffsetMap();

  // Suppose that we mapped string-1 of which length is `length1` to string-2
  // of which length is `length2` with producing map12, and we mapped
  // string-2 to string-3 of which length is `length3` with producing map23.
  // This constructor creates a TextOffsetMap instance for mapping string-1
  // to string-3.
  TextOffsetMap(uint32_t length1,
                const TextOffsetMap& map12,
                uint32_t length2,
                const TextOffsetMap& map23,
                uint32_t length3);

  TextOffsetMap(const TextOffsetMap&);
  TextOffsetMap& operator=(const TextOffsetMap&);
  TextOffsetMap(TextOffsetMap&&);
  TextOffsetMap& operator=(TextOffsetMap&&);

  ~TextOffsetMap();

  bool IsEmpty() const { return entries_.empty(); }

  const std::vector<Entry>& Entries() const { return entries_; }

  void Clear() { entries_.clear(); }

  void Append(uint32_t source, uint32_t target);
  void Append(const icu::Edits& edits);

  // This returns a list of which size is `new_length`. The Nth element of
  // the list represents the source character length of the Nth character
  // in the destination string.
  std::vector<uint32_t> CreateLengthMap(uint32_t old_length,
                                        uint32_t new_length) const;

  uint32_t MapOffset(uint32_t offset) const;
  uint32_t InverseMapOffset(uint32_t offset) const;

 private:
  std::vector<Entry> entries_;
};

}  // namespace mitto::text

#endif  // MITTO_TEXT_TEXT_OFFSET_MAP_H_
