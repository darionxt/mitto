// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The names that an element is a part by, and how a host passes them on with
// its exportparts attribute.
//
// Upstream: third_party/blink/renderer/core/css/part_names.h
// Upstream: third_party/blink/renderer/core/css/part_names.cc
// Upstream: third_party/blink/renderer/core/dom/names_map.cc

#ifndef MITTO_DOM_PART_NAMES_H_
#define MITTO_DOM_PART_NAMES_H_

#include <functional>
#include <set>
#include <string>
#include <string_view>

namespace mitto {

class PartNames {
 public:
  // From the value of a part attribute.
  explicit PartNames(std::u16string_view part);
  PartNames(const PartNames&) = delete;
  PartNames& operator=(const PartNames&) = delete;
  ~PartNames();

  // Goes out of the tree of a host whose exportparts attribute is `names_map`,
  // such as "inner, inner: outer": a name becomes the names that it maps to,
  // and is gone if there are none. Blink's PushMap().
  void ExportThrough(std::u16string_view names_map);

  bool Contains(std::u16string_view name) const;
  bool empty() const { return names_.empty(); }

 private:
  std::set<std::u16string, std::less<>> names_;
};

}  // namespace mitto

#endif  // MITTO_DOM_PART_NAMES_H_
