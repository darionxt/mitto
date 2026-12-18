// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/cascade_layer.h"

#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/style/rule_set.h"

namespace mitto {

namespace {

void AppendSubLayerNames(const CascadeLayer& layer,
                         const std::string& prefix,
                         std::string& text) {
  for (const std::unique_ptr<CascadeLayer>& sub_layer :
       layer.DirectSubLayers()) {
    const std::string name =
        base::StrCat({prefix, sub_layer->Name().empty()
                                  ? "(anonymous)"
                                  : base::UTF16ToUTF8(sub_layer->Name())});
    if (!text.empty()) {
      text += ",";
    }
    text += name;
    AppendSubLayerNames(*sub_layer, name + ".", text);
  }
}

// Which layer of the whole each layer of a rule set is.
using MergedLayers =
    std::vector<std::pair<const CascadeLayer*, const CascadeLayer*>>;

void MergeLayers(const CascadeLayer& layer,
                 CascadeLayer& into,
                 MergedLayers& merged) {
  merged.emplace_back(&layer, &into);
  for (const std::unique_ptr<CascadeLayer>& sub_layer :
       layer.DirectSubLayers()) {
    MergeLayers(*sub_layer, into.GetOrAddSubLayer({sub_layer->Name()}), merged);
  }
}

using LayerOrders = absl::flat_hash_map<const CascadeLayer*, uint16_t>;

// A layer comes after those in it, as what it holds itself does.
void OrderLayers(const CascadeLayer& layer, LayerOrders& orders) {
  for (const std::unique_ptr<CascadeLayer>& sub_layer :
       layer.DirectSubLayers()) {
    OrderLayers(*sub_layer, orders);
  }
  orders.emplace(&layer, static_cast<uint16_t>(orders.size()));
}

}  // namespace

CascadeLayer::CascadeLayer(std::u16string name) : name_(std::move(name)) {}
CascadeLayer::~CascadeLayer() = default;

CascadeLayer& CascadeLayer::GetOrAddSubLayer(const CssLayerName& name) {
  CascadeLayer* layer = this;
  for (const std::u16string& part : name) {
    layer = &layer->GetOrAddDirectSubLayer(part);
  }
  return *layer;
}

CascadeLayer& CascadeLayer::GetOrAddDirectSubLayer(std::u16string_view name) {
  if (!name.empty()) {
    for (const std::unique_ptr<CascadeLayer>& sub_layer : direct_sub_layers_) {
      if (sub_layer->Name() == name) {
        return *sub_layer;
      }
    }
  }
  return *direct_sub_layers_.emplace_back(
      std::make_unique<CascadeLayer>(std::u16string(name)));
}

std::string CascadeLayer::ToStringForTesting() const {
  std::string text;
  AppendSubLayerNames(*this, "", text);
  return text;
}

CascadeLayerMap::CascadeLayerMap(base::span<const RuleSet* const> rule_sets) {
  MergedLayers merged;
  for (const RuleSet* const rule_set : rule_sets) {
    if (const CascadeLayer* const layers = rule_set->CascadeLayers()) {
      MergeLayers(*layers, root_, merged);
    }
  }

  LayerOrders orders;
  OrderLayers(root_, orders);
  orders[&root_] = kImplicitOuterLayerOrder;

  for (const auto& [layer, into] : merged) {
    layer_orders_.emplace(layer, orders.at(into));
  }
}

CascadeLayerMap::~CascadeLayerMap() = default;

uint16_t CascadeLayerMap::LayerOrder(const CascadeLayer* layer) const {
  if (!layer) {
    return kImplicitOuterLayerOrder;
  }
  const auto it = layer_orders_.find(layer);
  CHECK(it != layer_orders_.end());
  return it->second;
}

}  // namespace mitto
