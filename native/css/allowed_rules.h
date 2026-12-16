// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The rules that may stand at a place in a style sheet, as a set of at-rules
// and kinds of qualified rules.
//
// Upstream: third_party/blink/renderer/core/css/parser/allowed_rules.h

#ifndef MITTO_CSS_ALLOWED_RULES_H_
#define MITTO_CSS_ALLOWED_RULES_H_

#include <stdint.h>

#include <initializer_list>

#include "mitto/css/css_at_rule_id.h"

namespace mitto {

// What a rule that starts with no at-keyword is.
enum class CssQualifiedRuleType {
  kStyle,
  kKeyframe,
};

class AllowedRules {
 public:
  constexpr AllowedRules() = default;
  constexpr AllowedRules(std::initializer_list<CssAtRuleId> ids) {
    for (const CssAtRuleId id : ids) {
      bits_ |= Bit(id);
    }
  }
  constexpr explicit AllowedRules(CssQualifiedRuleType type)
      : bits_(Bit(type)) {}

  constexpr bool Has(CssAtRuleId id) const { return bits_ & Bit(id); }
  constexpr bool Has(CssQualifiedRuleType type) const {
    return bits_ & Bit(type);
  }
  constexpr void Remove(CssAtRuleId id) { bits_ &= ~Bit(id); }

  friend constexpr AllowedRules operator|(AllowedRules a, AllowedRules b) {
    a.bits_ |= b.bits_;
    return a;
  }

 private:
  // The qualified rules have the bits after those of the at-rules.
  static constexpr uint64_t Bit(CssAtRuleId id) {
    return uint64_t{1} << static_cast<int>(id);
  }
  static constexpr uint64_t Bit(CssQualifiedRuleType type) {
    return uint64_t{1} << (static_cast<int>(CssAtRuleId::kCustomMedia) + 1 +
                           static_cast<int>(type));
  }
  static_assert(static_cast<int>(CssAtRuleId::kCustomMedia) + 2 < 64);

  uint64_t bits_ = 0;
};

}  // namespace mitto

#endif  // MITTO_CSS_ALLOWED_RULES_H_
