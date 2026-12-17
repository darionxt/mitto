// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The results of the last layouts that only measured a box.
//
// Upstream: third_party/blink/renderer/core/layout/measure_cache.h
// Upstream: third_party/blink/renderer/core/layout/measure_cache.cc

#ifndef MITTO_LAYOUT_MEASURE_CACHE_H_
#define MITTO_LAYOUT_MEASURE_CACHE_H_

#include <cstddef>
#include <optional>

#include "mitto/dom/heap_value_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class BlockNode;
class ConstraintSpace;
class LayoutResult;
struct FragmentGeometry;

// Implements an N-way LRU cache for "measure" layout results.
//
// Some layout algorithms (grid in particular) will measure an element multiple
// times with different constraint spaces.
//
// This cache is designed to handle these multiple measure passes.
class MeasureCache final : public cppgc::GarbageCollected<MeasureCache> {
 public:
  // A single layout pass can add up to 6 entries into this cache due to grid's
  // multi-pass algorithm.
  static constexpr size_t kMaxCacheEntries = 8;

  MeasureCache();
  MeasureCache(const MeasureCache&) = delete;
  MeasureCache& operator=(const MeasureCache&) = delete;

  void Trace(cppgc::Visitor* visitor) const;

  // Finds a layout result match. Performs a full size-based cache test,
  // potentially populating `fragment_geometry`.
  const LayoutResult* Find(const BlockNode& node,
                           const ConstraintSpace& new_space,
                           std::optional<FragmentGeometry>* fragment_geometry);

  void Add(const LayoutResult* result);

  void Clear();

  void LayoutObjectWillBeDestroyed();
  // Drops the children of every fragment but the one of `except`.
  void SetFragmentChildrenInvalid(const LayoutResult* except);

 private:
  // The last used one is the last.
  HeapValueVector<cppgc::Member<const LayoutResult>> cache_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_MEASURE_CACHE_H_
