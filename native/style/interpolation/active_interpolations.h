// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the animations of an element do to its style at one time.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_interpolations.h

#ifndef MITTO_STYLE_INTERPOLATION_ACTIVE_INTERPOLATIONS_H_
#define MITTO_STYLE_INTERPOLATION_ACTIVE_INTERPOLATIONS_H_

#include <stddef.h>

#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "mitto/css/css_property_id.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace mitto {

class CssPropertyName;
struct Interpolation;

class ActiveInterpolations {
 public:
  // The interpolations of one property, from the lowest one up.
  using Stack = std::vector<const Interpolation*>;

  ActiveInterpolations();
  ActiveInterpolations(ActiveInterpolations&&);
  ActiveInterpolations& operator=(ActiveInterpolations&&);
  ~ActiveInterpolations();

  // Puts `interpolation` on top of those of its property, and drops them if
  // they do not count any more. It must outlive this.
  void Add(const Interpolation& interpolation);
  // From here on Add() takes those of transitions, which do nothing to a
  // property that another animation has.
  void BeginTransitions();

  bool empty() const { return stacks_.empty(); }
  bool Contains(const CssPropertyName& property) const;
  // One for each property that has any, none of them empty.
  const std::vector<Stack>& Stacks() const { return stacks_; }
  // Whether the one of Stacks() at `index` is of transitions.
  bool IsTransition(size_t index) const {
    return first_transition_ && index >= *first_transition_;
  }

 private:
  // The name is that of a custom property, as an interpolation has it.
  using Property = std::pair<CssPropertyId, std::u16string_view>;

  static Property KeyOf(const CssPropertyName& property);

  std::vector<Stack> stacks_;
  std::optional<size_t> first_transition_;
  // The place of each property's in `stacks_`.
  absl::flat_hash_map<Property, size_t> places_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_ACTIVE_INTERPOLATIONS_H_
