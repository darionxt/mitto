// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The computed values of the columns shorthand and of the older properties of
// breaks.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#ifndef MITTO_STYLE_COMPUTED_VALUE_LAYOUT_H_
#define MITTO_STYLE_COMPUTED_VALUE_LAYOUT_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/computed_style_base_constants.h"
#include "mitto/css/css_value.h"
#include "mitto/style/computed_value.h"

namespace mitto {

class ComputedStyle;

// The values of the shorthands whose longhands say more together than in a row.
// Each may be null, or an empty list, where the shorthand cannot say what they
// are.
namespace computed_value_functions {

scoped_refptr<const CssValue> ValueOfColumnsShorthand(
    const ComputedStyle& style,
    CssValuePhase phase);

// Those that older properties have for break-after and its like.
scoped_refptr<const CssValue> ValueOfPageBreak(EBreakBetween value);
scoped_refptr<const CssValue> ValueOfPageBreak(EBreakInside value);
scoped_refptr<const CssValue> ValueOfWebkitColumnBreak(EBreakBetween value);
scoped_refptr<const CssValue> ValueOfWebkitColumnBreak(EBreakInside value);

}  // namespace computed_value_functions

}  // namespace mitto

#endif  // MITTO_STYLE_COMPUTED_VALUE_LAYOUT_H_
