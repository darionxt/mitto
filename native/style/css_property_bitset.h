// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A set of properties, which goes through those in it in the order of their
// IDs.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_bitset.h

#ifndef MITTO_STYLE_CSS_PROPERTY_BITSET_H_
#define MITTO_STYLE_CSS_PROPERTY_BITSET_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <bit>

#include "mitto/css/css_property_id.h"

namespace mitto {

// No alias may be in it.
class CssPropertyBitset {
 public:
  bool operator==(const CssPropertyBitset& other) const = default;

  void Set(CssPropertyId id) { chunks_[Chunk(id)] |= Bit(id); }
  bool Has(CssPropertyId id) const { return chunks_[Chunk(id)] & Bit(id); }
  void Reset() { chunks_.fill(0); }

  // Calls `visit` with each property in the set that is of high priority, as a
  // style takes those before the others, or with each of the others.
  template <typename Visitor>
  void ForEachOfHighPriority(Visitor visit) const {
    ForEachInChunk(0, chunks_[0] & kHighPriorityMask, visit);
  }
  template <typename Visitor>
  void ForEachOther(Visitor visit) const {
    ForEachInChunk(0, chunks_[0] & ~kHighPriorityMask, visit);
    for (size_t i = 1; i < chunks_.size(); ++i) {
      ForEachInChunk(i, chunks_[i], visit);
    }
  }

 private:
  static constexpr size_t kBits = kLastCssPropertyId + 1;
  static constexpr int kLastHighPriority =
      static_cast<int>(kLastHighPriorityCssProperty);
  static_assert(kLastHighPriority < 63,
                "the properties of high priority are in the first chunk");
  static constexpr uint64_t kHighPriorityMask =
      ((uint64_t{1} << (kLastHighPriority + 1)) - 1) &
      ~((uint64_t{1} << kFirstCssPropertyId) - 1);

  static constexpr size_t Chunk(CssPropertyId id) {
    return static_cast<size_t>(id) / 64;
  }
  static constexpr uint64_t Bit(CssPropertyId id) {
    return uint64_t{1} << (static_cast<size_t>(id) % 64);
  }

  template <typename Visitor>
  static void ForEachInChunk(size_t chunk, uint64_t bits, Visitor visit) {
    while (bits) {
      visit(static_cast<CssPropertyId>(chunk * 64 + std::countr_zero(bits)));
      // Clears the lowest bit.
      bits &= bits - 1;
    }
  }

  std::array<uint64_t, (kBits + 63) / 64> chunks_ = {};
};

}  // namespace mitto

#endif  // MITTO_STYLE_CSS_PROPERTY_BITSET_H_
