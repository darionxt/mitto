// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a rule or a selector is nested in.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_nesting_type.h

#ifndef MITTO_CSS_CSS_NESTING_TYPE_H_
#define MITTO_CSS_CSS_NESTING_TYPE_H_

#include <stdint.h>

namespace mitto {

// The order matters: kNesting also means kScope, so the greater of two is what
// holds for both.
enum class CssNestingType : uint8_t {
  // Nothing, where & resolves as :scope.
  kNone,
  // @scope:
  // https://drafts.csswg.org/css-cascade-6/#scope-atrule
  kScope,
  // A style rule, whose selectors & stands for:
  // https://drafts.csswg.org/css-nesting-1/#nest-selector
  kNesting,
  // @function, which parses as kNesting does but takes no qualified rules, and
  // makes its bare declarations function declarations.
  kFunction,
  // @mixin, which parses as kFunction does.
  kMixin,
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_NESTING_TYPE_H_
