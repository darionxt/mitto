// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What decides which declaration of a property an element gets.
//
// Upstream: third_party/blink/renderer/core/css/resolver/cascade_priority.h

#ifndef MITTO_STYLE_CASCADE_PRIORITY_H_
#define MITTO_STYLE_CASCADE_PRIORITY_H_

#include <stddef.h>
#include <stdint.h>

#include "mitto/style/match_result.h"

namespace mitto {

// The higher of two wins. Above all counts who a declaration comes from and
// whether it is important, then, from higher to lower:
//
// - the tree of nodes whose sheet has it
// - position-try-fallbacks' tactics, then @position-try, then the style
//   attribute
// - its cascade layer
// - the place of its rule among those that match, which are in the order of
//   specificity and then of appearance, and its own place in the rule
//
// Importance turns the order of the origins, the trees and the layers around,
// so it inverts their bits.
class CascadePriority {
 public:
  // What a declaration of a rule has, at most 2^16 rules of as many.
  struct Declaration {
    CascadeOrigin origin = CascadeOrigin::kNone;
    bool is_important = false;
    uint16_t tree_order = 0;
    bool is_inline_style = false;
    bool is_try_style = false;
    bool is_try_tactics_style = false;
    uint16_t layer_order = 0;
    uint16_t rule_index = 0;
    uint16_t declaration_index = 0;
  };

  // Less than that of any declaration.
  CascadePriority() = default;
  explicit CascadePriority(CascadeOrigin origin)
      : CascadePriority(Declaration{.origin = origin}) {}
  explicit CascadePriority(const Declaration& declaration)
      : low_bits_(
            uint64_t{declaration.declaration_index} << kDeclarationIndexOffset |
            uint64_t{declaration.rule_index} << kRuleIndexOffset |
            uint64_t{Encode(declaration.layer_order, declaration.is_important)}
                << kLayerOrderOffset |
            uint64_t{declaration.is_inline_style} << kIsInlineStyleOffset |
            uint64_t{declaration.is_try_style} << kIsTryStyleOffset |
            uint64_t{declaration.is_try_tactics_style}
                << kIsTryTacticsStyleOffset),
        high_bits_(
            uint32_t{Encode(declaration.tree_order, declaration.is_important)} |
            EncodeOrigin(declaration.origin, declaration.is_important)
                << kOriginOffset) {}

  bool operator==(const CascadePriority& other) const = default;
  auto operator<=>(const CascadePriority& other) const {
    return high_bits_ != other.high_bits_ ? high_bits_ <=> other.high_bits_
                                          : low_bits_ <=> other.low_bits_;
  }

  bool IsImportant() const { return high_bits_ >> kImportantBit & 1; }
  CascadeOrigin Origin() const {
    const uint32_t origin = high_bits_ >> kOriginOffset;
    return static_cast<CascadeOrigin>(IsImportant() ? origin ^ 0xF : origin);
  }
  bool HasOrigin() const { return Origin() != CascadeOrigin::kNone; }
  size_t RuleIndex() const { return low_bits_ >> kRuleIndexOffset & 0xFFFF; }
  size_t DeclarationIndex() const {
    return low_bits_ >> kDeclarationIndexOffset & 0xFFFF;
  }
  bool IsInlineStyle() const { return low_bits_ >> kIsInlineStyleOffset & 1; }
  bool IsTryStyle() const { return low_bits_ >> kIsTryStyleOffset & 1; }

  // Whether the cascade has given the style the value of the declaration. It
  // counts for nothing between two declarations, which differ above it.
  bool IsApplied() const { return low_bits_ & 1; }
  void SetIsApplied(bool is_applied) {
    low_bits_ = (low_bits_ & ~uint64_t{1}) | uint64_t{is_applied};
  }

  // What orders whole layers: everything above the place of a rule, without
  // importance, since revert-layer goes back to the layer before in its normal
  // order also from an important declaration.
  uint64_t ForLayerComparison() const {
    uint64_t bits = low_bits_ >> kLayerOrderOffset |
                    uint64_t{high_bits_} << (64 - kLayerOrderOffset);
    if (IsImportant()) {
      bits ^= uint64_t{0xFFFF};
      bits ^= uint64_t{0xFFFFF} << (64 - kLayerOrderOffset);
    }
    return bits;
  }

 private:
  // Of low_bits_, whose lowest bit is IsApplied().
  static constexpr int kDeclarationIndexOffset = 1;
  static constexpr int kRuleIndexOffset = 17;
  static constexpr int kLayerOrderOffset = 33;
  static constexpr int kIsInlineStyleOffset = 49;
  static constexpr int kIsTryStyleOffset = 50;
  static constexpr int kIsTryTacticsStyleOffset = 51;
  // Of high_bits_, whose lowest 16 bits are the tree's order.
  static constexpr int kOriginOffset = 16;
  static constexpr int kImportantBit = 19;

  static constexpr uint16_t Encode(uint16_t order, bool is_important) {
    return is_important ? order ^ 0xFFFF : order;
  }
  static constexpr uint32_t EncodeOrigin(CascadeOrigin origin,
                                         bool is_important) {
    const uint32_t value = static_cast<uint32_t>(origin);
    return is_important ? value ^ 0xF : value;
  }

  uint64_t low_bits_ = 0;
  uint32_t high_bits_ = 0;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CASCADE_PRIORITY_H_
