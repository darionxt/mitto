// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/cascade_layer.h"

#include <functional>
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
  // Which layer of the whole each layer of a rule set is.
  std::vector<std::pair<const CascadeLayer*, const CascadeLayer*>> merged;
  const std::function<void(CascadeLayer&, const CascadeLayer&)> merge =
      [&](CascadeLayer& into, const CascadeLayer& layer) {
        merged.emplace_back(&layer, &into);
        for (const std::unique_ptr<CascadeLayer>& sub_layer :
             layer.DirectSubLayers()) {
          merge(into.GetOrAddSubLayer({sub_layer->Name()}), *sub_layer);
        }
      };
  for (const RuleSet* const rule_set : rule_sets) {
    if (const CascadeLayer* const layers = rule_set->CascadeLayers()) {
      merge(root_, *layers);
    }
  }

  // A layer comes after those in it, which is what it holds itself.
  absl::flat_hash_map<const CascadeLayer*, uint16_t> orders;
  uint16_t next = 0;
  const std::function<void(const CascadeLayer&)> order =
      [&](const CascadeLayer& layer) {
        for (const std::unique_ptr<CascadeLayer>& sub_layer :
             layer.DirectSubLayers()) {
          order(*sub_layer);
        }
        orders.emplace(&layer, next++);
      };
  order(root_);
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
