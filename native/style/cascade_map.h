// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The declarations of each property that apply to an element, from the one that
// wins down.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_map.h
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_map.cc

#ifndef MITTO_STYLE_CASCADE_MAP_H_
#define MITTO_STYLE_CASCADE_MAP_H_

#include <stddef.h>
#include <stdint.h>

#include <array>
#include <string_view>
#include <vector>

#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property_id.h"
#include "mitto/style/cascade_priority.h"
#include "mitto/style/css_property_bitset.h"
#include "mitto/style/css_property_ref.h"
#include "mitto/style/variable_names.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace mitto {

class CascadeMap {
  STACK_ALLOCATED();

 public:
  CascadeMap();
  CascadeMap(const CascadeMap&) = delete;
  CascadeMap& operator=(const CascadeMap&) = delete;
  ~CascadeMap();

  // Adds a declaration of a property, whose origin, tree and layer must not be
  // below those of the property's others. A custom property's name must outlive
  // the map.
  void Add(const CssPropertyRef& property, CascadePriority priority);

  // The declaration that wins, or null for a property without one. A pointer
  // into the map is valid until the next call of Add().
  CascadePriority* Find(const CssPropertyRef& property);
  const CascadePriority* Find(const CssPropertyRef& property) const;
  // The highest declaration whose origin is `origin` or below.
  const CascadePriority* FindOrigin(const CssPropertyRef& property,
                                    CascadeOrigin origin) const;
  // The highest declaration of a layer below that of `revert_from`, or of a
  // rule below its rule, which no animation is.
  const CascadePriority* FindRevertLayer(const CssPropertyRef& property,
                                         CascadePriority revert_from) const;
  const CascadePriority* FindRevertRule(const CssPropertyRef& property,
                                        CascadePriority revert_from) const;

  // The longhands that have a declaration.
  const CssPropertyBitset& Longhands() const { return longhands_; }
  // Calls `visit` with each custom property that has one, in the order of
  // Blink's hash table of them, which their first declarations went into: the
  // order of applying them, which random() in a function and cycles go by.
  template <typename Visitor>
  void ForEachCustomProperty(Visitor visit) const {
    for (const std::u16string_view name :
         InHashTableOrderAsInserted(custom_property_names_)) {
      visit(CssPropertyRef(name));
    }
  }

  void Reset();
  void ClearApplied();

 private:
  // An entry of the list of a property's declarations, which goes down.
  struct Node {
    CascadePriority priority;
    uint32_t next = kNone;
  };

  static constexpr uint32_t kNone = UINT32_MAX;

  // The first node of a property's list, or kNone.
  uint32_t Head(const CssPropertyRef& property) const;
  uint32_t& MutableHead(const CssPropertyRef& property);
  // The first declaration in the list of which `matches` is true.
  template <typename Predicate>
  const CascadePriority* FindIf(const CssPropertyRef& property,
                                Predicate matches) const;

  CssPropertyBitset longhands_;
  // By ID. Only the heads of longhands_ are set.
  std::array<uint32_t, kLastCssPropertyId + 1> heads_;
  absl::flat_hash_map<std::u16string_view, uint32_t> custom_properties_;
  std::vector<std::u16string_view> custom_property_names_;
  std::vector<Node> nodes_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CASCADE_MAP_H_
