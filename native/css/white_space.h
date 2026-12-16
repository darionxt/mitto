// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The keywords that `white-space` had when it was a longhand itself, and the
// longhands that each stands for now:
// https://drafts.csswg.org/css-text-4/#white-space-property
//
// Upstream: third_party/blink/renderer/core/css/white_space.h

#ifndef MITTO_CSS_WHITE_SPACE_H_
#define MITTO_CSS_WHITE_SPACE_H_

#include <optional>

#include "mitto/css/css_value_id.h"

namespace mitto {

struct WhiteSpaceLonghands {
  CssValueId collapse;
  CssValueId text_wrap_mode;

  friend bool operator==(const WhiteSpaceLonghands&,
                         const WhiteSpaceLonghands&) = default;
};

// The values of white-space-collapse and text-wrap-mode that `keyword` sets, or
// nothing if it is none of the keywords.
std::optional<WhiteSpaceLonghands> WhiteSpaceLonghandsOf(CssValueId keyword);

// The keyword that sets `longhands`, or nothing if none does.
std::optional<CssValueId> WhiteSpaceKeywordOf(
    const WhiteSpaceLonghands& longhands);

}  // namespace mitto

#endif  // MITTO_CSS_WHITE_SPACE_H_
