// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The cascade layers of a style sheet, and their order among those of all the
// sheets of a tree:
// https://drafts.csswg.org/css-cascade-5/#layering
//
// Upstream: third_party/blink/renderer/core/css/cascade_layer.h
// Upstream: third_party/blink/renderer/core/css/cascade_layer.cc
// Upstream: third_party/blink/renderer/core/css/cascade_layer_map.h
// Upstream: third_party/blink/renderer/core/css/cascade_layer_map.cc

#ifndef MITTO_STYLE_CASCADE_LAYER_H_
#define MITTO_STYLE_CASCADE_LAYER_H_

#include <stdint.h>

#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "mitto/css/style_rule.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace mitto {

class RuleSet;

// A layer with the layers in it, in the order in which they are first named.
// The root stands for the implicit layer outside all others.
class CascadeLayer {
 public:
  explicit CascadeLayer(std::u16string name = {});
  CascadeLayer(const CascadeLayer&) = delete;
  CascadeLayer& operator=(const CascadeLayer&) = delete;
  ~CascadeLayer();

  // "" for an anonymous layer, which is another each time.
  const std::u16string& Name() const { return name_; }
  const std::vector<std::unique_ptr<CascadeLayer>>& DirectSubLayers() const {
    return direct_sub_layers_;
  }

  CascadeLayer& GetOrAddSubLayer(const CssLayerName& name);

  // Each layer's full name, as in "a,a.b,(anonymous)".
  std::string ToStringForTesting() const;

 private:
  CascadeLayer& GetOrAddDirectSubLayer(std::u16string_view name);

  const std::u16string name_;
  std::vector<std::unique_ptr<CascadeLayer>> direct_sub_layers_;
};

// What orders the layers of the rule sets of a tree, where layers of the same
// name are one. It must not outlive the rule sets.
class CascadeLayerMap {
 public:
  // The order of what is in no layer, which comes after all layers.
  static constexpr uint16_t kImplicitOuterLayerOrder =
      std::numeric_limits<uint16_t>::max();

  explicit CascadeLayerMap(base::span<const RuleSet* const> rule_sets);
  CascadeLayerMap(const CascadeLayerMap&) = delete;
  CascadeLayerMap& operator=(const CascadeLayerMap&) = delete;
  ~CascadeLayerMap();

  // The order of a layer of one of the rule sets, or of none for null.
  uint16_t LayerOrder(const CascadeLayer* layer) const;
  // The layers of all the rule sets together.
  const CascadeLayer& Root() const { return root_; }

 private:
  CascadeLayer root_;
  absl::flat_hash_map<raw_ptr<const CascadeLayer>, uint16_t> layer_orders_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CASCADE_LAYER_H_
