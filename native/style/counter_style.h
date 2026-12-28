// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Andrew Wellington (proton@wiretapped.net)
// Copyright (C) 2010 Daniel Bates (dbates@intudata.com)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// How a counter style writes a number, for counter(), counters() and the
// markers of list items.
//
// Upstream: third_party/blink/renderer/core/css/counter_style.h
// Upstream: third_party/blink/renderer/core/css/counter_style.cc
// Upstream: third_party/blink/renderer/core/css/style_rule_counter_style.cc

#ifndef MITTO_STYLE_COUNTER_STYLE_H_
#define MITTO_STYLE_COUNTER_STYLE_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/style_rule.h"

namespace mitto {

class CssSymbolsValue;
class CssValue;

// What a marker draws in place of the characters of a counter style.
enum class SymbolMarker : uint8_t {
  kNone,
  // A disc, a circle or a square.
  kBullet,
  // The triangle of `disclosure-open` or `disclosure-closed`.
  kDisclosure,
};

class CounterStyle {
 public:
  // Whether `rule` has the symbols that its system needs, without which it
  // defines no style.
  static bool HasValidSymbols(const StyleRuleCounterStyle& rule);
  // CreateAnonymousCounterStyle(): the style that symbols() describes.
  static std::unique_ptr<const CounterStyle> CreateAnonymous(
      const CssSymbolsValue& symbols);

  // Of a rule with valid symbols.
  explicit CounterStyle(scoped_refptr<const StyleRuleCounterStyle> rule);
  CounterStyle(const CounterStyle&) = delete;
  CounterStyle& operator=(const CounterStyle&) = delete;
  ~CounterStyle();

  const std::u16string& Name() const { return rule_->Name(); }

  // Whether it still lacks the style that it extends, of the name.
  bool HasUnresolvedExtends() const {
    return system_ == System::kUnresolvedExtends;
  }
  const std::u16string& ExtendsName() const { return extends_name_; }
  // Takes from `extended`, which has no unresolved one itself, what its own
  // rule does not say.
  void ResolveExtends(const CounterStyle& extended);

  // One of the predefined styles that a marker shows as a symbol: disc,
  // circle, square, disclosure-open and disclosure-closed.
  void SetIsPredefinedSymbolMarker() { is_predefined_symbol_marker_ = true; }
  // RendersAsSymbolMarker() and IsDisclosureMarker(): the symbol if it is one
  // of those, or extends a disclosure one. It is the same for every number.
  SymbolMarker Symbol() const;

  const std::u16string& FallbackName() const { return fallback_name_; }
  // `fallback` writes the numbers that it cannot, and lives as long. Without
  // one `decimal` does.
  void SetFallback(const CounterStyle& fallback) { fallback_ = &fallback; }

  // https://drafts.csswg.org/css-counter-styles/#generate-a-counter
  std::u16string GenerateRepresentation(int value) const;
  // The same as a marker has it.
  std::u16string GenerateRepresentationWithPrefixAndSuffix(int value) const;

 private:
  enum class System : uint8_t {
    kCyclic,
    kFixed,
    kSymbolic,
    kAlphabetic,
    kNumeric,
    kAdditive,
    kHebrew,
    kSimpChineseInformal,
    kSimpChineseFormal,
    kTradChineseInformal,
    kTradChineseFormal,
    kKoreanHangulFormal,
    kKoreanHanjaInformal,
    kKoreanHanjaFormal,
    kLowerArmenian,
    kUpperArmenian,
    kEthiopicNumeric,
    kUnresolvedExtends,
  };

  // ToCounterStyleSystemEnum(), for the `system` of a rule, or null.
  static System ToSystem(const CssValue* value);
  static bool HasSymbols(System system);

  // The value of one of the rule's descriptors, or null.
  const CssValue* Descriptor(CssPropertyId id) const;

  // https://drafts.csswg.org/css-counter-styles/#counter-style-range
  bool RangeContains(int value) const;
  // https://drafts.csswg.org/css-counter-styles/#counter-style-negative
  bool NeedsNegativeSign(int value) const;
  // The representation by this style alone, or nullopt for a number that it
  // cannot write.
  std::optional<std::u16string> GenerateOwnRepresentation(int value) const;
  // https://drafts.csswg.org/css-counter-styles/#initial-representation-for-the-counter-value
  std::optional<std::u16string> GenerateInitialRepresentation(int value) const;
  // The symbols of those indexes one after the other, or nullopt for none.
  std::optional<std::u16string> IndexesToString(
      const std::vector<size_t>& indexes) const;

  const scoped_refptr<const StyleRuleCounterStyle> rule_;
  System system_ = System::kSymbolic;
  std::u16string extends_name_;
  std::u16string fallback_name_ = u"decimal";
  raw_ptr<const CounterStyle> fallback_ = nullptr;
  // The style that it extends, once resolved.
  raw_ptr<const CounterStyle> extended_style_ = nullptr;
  bool is_predefined_symbol_marker_ = false;

  // Of `symbols`, or of `additive-symbols` with their weights.
  std::vector<std::u16string> symbols_;
  std::vector<unsigned> additive_weights_;
  // None for `auto`.
  std::vector<std::pair<int, int>> range_;
  std::u16string prefix_;
  std::u16string suffix_ = u". ";
  std::u16string negative_prefix_ = u"-";
  std::u16string negative_suffix_;
  std::u16string pad_symbol_;
  size_t pad_length_ = 0;
  // For `fixed`.
  int first_symbol_value_ = 1;
};

}  // namespace mitto

#endif  // MITTO_STYLE_COUNTER_STYLE_H_
