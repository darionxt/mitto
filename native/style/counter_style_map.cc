// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/counter_style_map.cc
// Upstream: third_party/blink/renderer/core/css/ua_counter_style_map.cc

#include "mitto/style/counter_style_map.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/style/ua_counter_styles.h"

namespace mitto {

namespace {

// IsPredefinedSymbolMarkerName().
constexpr std::string_view kPredefinedSymbolMarkers[] = {
    "disc", "square", "circle", "disclosure-open", "disclosure-closed"};

}  // namespace

CounterStyleMap::CounterStyleMap(const bindings::RuntimeFeatureSet& features)
    : features_(features) {}

CounterStyleMap::CounterStyleMap(const Rules& rules,
                                 scoped_refptr<const CounterStyleMap> outer)
    : features_(outer->features_), outer_(std::move(outer)) {
  for (const scoped_refptr<const StyleRuleCounterStyle>& rule : rules) {
    DCHECK(CounterStyle::HasValidSymbols(*rule));
    counter_styles_.emplace(rule->Name(), std::make_unique<CounterStyle>(rule));
  }
  for (const auto& [name, counter_style] : counter_styles_) {
    if (counter_style->HasUnresolvedExtends()) {
      ResolveExtendsFor(*counter_style);
    }
  }
  for (const auto& [name, counter_style] : counter_styles_) {
    ResolveFallbackFor(*counter_style);
  }
}

CounterStyleMap::~CounterStyleMap() = default;

const CounterStyle& CounterStyleMap::Find(std::u16string_view name) const {
  const CounterStyle* const counter_style = Lookup(name);
  return counter_style ? *counter_style : Decimal();
}

CounterStyle& CounterStyleMap::Decimal() const {
  // No rule can take the name.
  CounterStyle* const decimal = Lookup(u"decimal");
  CHECK(decimal);
  return *decimal;
}

CounterStyle* CounterStyleMap::Lookup(std::u16string_view name) const {
  const auto found = counter_styles_.find(name);
  if (found != counter_styles_.end()) {
    return found->second.get();
  }
  return outer_ ? outer_->Lookup(name) : CreateUaCounterStyle(name);
}

CounterStyle* CounterStyleMap::CreateUaCounterStyle(
    std::u16string_view name) const {
  const std::string ascii_name = base::UTF16ToUTF8(name);
  const std::optional<std::string_view> descriptors =
      DescriptorsOfUaCounterStyle(ascii_name);
  if (!descriptors) {
    return nullptr;
  }

  CssParserContext::Options options;
  options.features = features_;
  options.mode = CssParserMode::kUaSheetMode;
  const std::unique_ptr<StyleSheetRules> sheet = ParseStyleSheet(
      base::ASCIIToUTF16(base::StrCat(
          {"@counter-style ", ascii_name, "{", *descriptors, "}"})),
      base::MakeRefCounted<CssParserContext>(std::move(options)));
  CHECK_EQ(sheet->child_rules.size(), 1u);
  const auto& rule = To<StyleRuleCounterStyle>(*sheet->child_rules[0]);
  CHECK(CounterStyle::HasValidSymbols(rule))
      << "Predefined counter style " << ascii_name << " has invalid symbols";

  CounterStyle& counter_style =
      *counter_styles_
           .emplace(name,
                    std::make_unique<CounterStyle>(base::WrapRefCounted(&rule)))
           .first->second;
  if (std::ranges::contains(kPredefinedSymbolMarkers, ascii_name)) {
    counter_style.SetIsPredefinedSymbolMarker();
  }
  if (counter_style.HasUnresolvedExtends()) {
    ResolveExtendsFor(counter_style);
  }
  ResolveFallbackFor(counter_style);
  return &counter_style;
}

void CounterStyleMap::ResolveExtendsFor(CounterStyle& counter_style) const {
  DCHECK(counter_style.HasUnresolvedExtends());

  std::vector<CounterStyle*> extends_chain = {&counter_style};
  std::set<const CounterStyle*> unresolved_styles;
  do {
    unresolved_styles.insert(extends_chain.back());
    extends_chain.push_back(Lookup(extends_chain.back()->ExtendsName()));
  } while (extends_chain.back() &&
           extends_chain.back()->HasUnresolvedExtends() &&
           !unresolved_styles.contains(extends_chain.back()));

  // If one or more @counter-style rules form a cycle with their extends values,
  // all of the counter styles participating in the cycle must be treated as if
  // they were extending the 'decimal' counter style instead.
  if (extends_chain.back() && extends_chain.back()->HasUnresolvedExtends()) {
    const CounterStyle* const cycle_start = extends_chain.back();
    do {
      extends_chain.back()->ResolveExtends(Decimal());
      extends_chain.pop_back();
    } while (extends_chain.back() != cycle_start);
  }

  const CounterStyle* next = extends_chain.back();
  while (extends_chain.size() > 1u) {
    extends_chain.pop_back();
    extends_chain.back()->ResolveExtends(next ? *next : Decimal());
    next = extends_chain.back();
  }
}

void CounterStyleMap::ResolveFallbackFor(CounterStyle& counter_style) const {
  if (const CounterStyle* const fallback =
          Lookup(counter_style.FallbackName())) {
    counter_style.SetFallback(*fallback);
  }
}

}  // namespace mitto
