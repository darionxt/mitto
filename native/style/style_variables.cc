// Copyright 2019 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/style_variables.h"

#include <map>
#include <utility>

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/memory/values_equivalent.h"

namespace mitto {

namespace {

// How many layers a look-up goes through at most. A style over as many of its
// ancestors' gets a layer with all of their entries.
constexpr int kMaxDepth = 8;

}  // namespace

// What is set of a property in one layer. Data and value are set apart.
struct StyleVariables::Entry {
  std::optional<scoped_refptr<const CssVariableData>> data;
  std::optional<scoped_refptr<const CssValue>> value;
};

class StyleVariables::Layer : public base::RefCounted<Layer> {
 public:
  using Entries = std::map<std::u16string, Entry, std::less<>>;

  // Over `below`, which may be null.
  explicit Layer(scoped_refptr<const Layer> below)
      : depth_(below ? below->depth_ + 1 : 1), below_(std::move(below)) {
    if (depth_ > kMaxDepth) {
      entries_ = below_->AllEntries();
      below_ = nullptr;
      depth_ = 1;
    }
  }
  Layer(const Layer&) = delete;
  Layer& operator=(const Layer&) = delete;

  // What `get` gives for the first entry of `name` for which it gives one.
  template <typename Get>
  auto Find(std::u16string_view name, Get get) const {
    for (const Layer* layer = this; layer; layer = layer->below_.get()) {
      if (const auto it = layer->entries_.find(name);
          it != layer->entries_.end()) {
        if (auto found = get(it->second)) {
          return found;
        }
      }
    }
    return decltype(get(std::declval<const Entry&>()))();
  }

  // The topmost layer that is under both, or null.
  static const Layer* Shared(const Layer* a, const Layer* b) {
    while (a != b) {
      if (!b || (a && a->depth_ > b->depth_)) {
        a = a->below_.get();
      } else {
        b = b->below_.get();
      }
    }
    return a;
  }

  // Whether `is_equal` holds for every name that is set in the layers of `top`
  // over `end`, each of which may be null.
  template <typename IsEqual>
  static bool AllOf(const Layer* top, const Layer* end, IsEqual is_equal) {
    for (const Layer* layer = top; layer != end; layer = layer->below_.get()) {
      for (const auto& [name, entry] : layer->entries_) {
        if (!is_equal(name)) {
          return false;
        }
      }
    }
    return true;
  }

  Entries AllEntries() const {
    Entries all = below_ ? below_->AllEntries() : Entries();
    for (const auto& [name, entry] : entries_) {
      Entry& merged = all[name];
      if (entry.data) {
        merged.data = entry.data;
      }
      if (entry.value) {
        merged.value = entry.value;
      }
    }
    return all;
  }

  Entry& GetOrCreate(std::u16string_view name) {
    const auto it = entries_.find(name);
    return it != entries_.end()
               ? it->second
               : entries_.try_emplace(std::u16string(name)).first->second;
  }

 private:
  friend class base::RefCounted<Layer>;
  ~Layer() = default;

  int depth_;
  Entries entries_;
  scoped_refptr<const Layer> below_;
};

StyleVariables::StyleVariables() = default;
StyleVariables::StyleVariables(const StyleVariables& other) = default;
StyleVariables::StyleVariables(StyleVariables&& other) = default;
StyleVariables& StyleVariables::operator=(const StyleVariables& other) =
    default;
StyleVariables& StyleVariables::operator=(StyleVariables&& other) = default;
StyleVariables::~StyleVariables() = default;

bool StyleVariables::operator==(const StyleVariables& other) const {
  // Only what either set over the layers that both have can differ.
  const Layer* shared = Layer::Shared(layer_.get(), other.layer_.get());
  auto is_equal = [&](std::u16string_view name) {
    auto has_same = [](const auto& a, const auto& b) {
      return a.has_value() == b.has_value() &&
             (!a || base::ValuesEquivalent(*a, *b));
    };
    return has_same(GetData(name), other.GetData(name)) &&
           has_same(GetValue(name), other.GetValue(name));
  };
  return Layer::AllOf(layer_.get(), shared, is_equal) &&
         Layer::AllOf(other.layer_.get(), shared, is_equal);
}

std::optional<const CssVariableData*> StyleVariables::GetData(
    std::u16string_view name) const {
  if (!layer_) {
    return std::nullopt;
  }
  return layer_->Find(name, [](const Entry& entry) {
    return entry.data ? std::make_optional(entry.data->get()) : std::nullopt;
  });
}

std::optional<const CssValue*> StyleVariables::GetValue(
    std::u16string_view name) const {
  if (!layer_) {
    return std::nullopt;
  }
  return layer_->Find(name, [](const Entry& entry) {
    return entry.value ? std::make_optional(entry.value->get()) : std::nullopt;
  });
}

void StyleVariables::SetData(std::u16string_view name,
                             scoped_refptr<const CssVariableData> data) {
  DCHECK(!data || !data->NeedsVariableResolution());
  OwnEntry(name).data = std::move(data);
}

void StyleVariables::SetValue(std::u16string_view name,
                              scoped_refptr<const CssValue> value) {
  OwnEntry(name).value = std::move(value);
}

StyleVariables::Entry& StyleVariables::OwnEntry(std::u16string_view name) {
  if (!layer_ || !layer_->HasOneRef()) {
    layer_ = base::MakeRefCounted<Layer>(std::move(layer_));
  }
  return layer_->GetOrCreate(name);
}

}  // namespace mitto
