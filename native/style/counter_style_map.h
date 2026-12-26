// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The counter styles that the rules of a tree define, or Chrome itself.
//
// Upstream: third_party/blink/renderer/core/css/counter_style_map.h
// Upstream: third_party/blink/renderer/core/css/counter_style_map.cc
// Upstream: third_party/blink/renderer/core/css/ua_counter_style_map.cc

#ifndef MITTO_STYLE_COUNTER_STYLE_MAP_H_
#define MITTO_STYLE_COUNTER_STYLE_MAP_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/style_rule.h"
#include "mitto/style/counter_style.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"

namespace mitto {

// It does not change: other rules make another map.
class CounterStyleMap : public base::RefCounted<CounterStyleMap> {
 public:
  using Rules = std::vector<scoped_refptr<const StyleRuleCounterStyle>>;

  // GetUACounterStyleMap(): Chrome's own.
  explicit CounterStyleMap(const bindings::RuntimeFeatureSet& features);
  // Those of `rules`, which have valid symbols and each another name, and those
  // of `outer` that these do not hide.
  CounterStyleMap(const Rules& rules,
                  scoped_refptr<const CounterStyleMap> outer);
  CounterStyleMap(const CounterStyleMap&) = delete;
  CounterStyleMap& operator=(const CounterStyleMap&) = delete;

  // Null for Chrome's own.
  const CounterStyleMap* Outer() const { return outer_.get(); }

  // StyleEngine::FindCounterStyleAcrossScopes(): the style of the name, or
  // `decimal` if there is none. It lives as long as the map.
  const CounterStyle& Find(std::u16string_view name) const;

 private:
  friend class base::RefCounted<CounterStyleMap>;
  ~CounterStyleMap();

  CounterStyle& Decimal() const;
  // The style of the name, here or farther out, or null.
  CounterStyle* Lookup(std::u16string_view name) const;
  // CreateUACounterStyle(): null for a name that Chrome has no style of.
  CounterStyle* CreateUaCounterStyle(std::u16string_view name) const;
  void ResolveExtendsFor(CounterStyle& counter_style) const;
  void ResolveFallbackFor(CounterStyle& counter_style) const;

  const bindings::RuntimeFeatureSet features_;
  const scoped_refptr<const CounterStyleMap> outer_;
  // Chrome's own come in when they are first asked for.
  mutable absl::flat_hash_map<std::u16string, std::unique_ptr<CounterStyle>>
      counter_styles_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_COUNTER_STYLE_MAP_H_
