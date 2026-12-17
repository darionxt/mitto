// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/white_space.h"

#include <algorithm>
#include <iterator>

namespace mitto {

namespace {

struct Keyword {
  CssValueId id;
  WhiteSpaceLonghands longhands;
};

constexpr Keyword kKeywords[] = {
    {CssValueId::kNormal, {CssValueId::kCollapse, CssValueId::kWrap}},
    {CssValueId::kNowrap, {CssValueId::kCollapse, CssValueId::kNowrap}},
    {CssValueId::kPre, {CssValueId::kPreserve, CssValueId::kNowrap}},
    {CssValueId::kPreLine, {CssValueId::kPreserveBreaks, CssValueId::kWrap}},
    {CssValueId::kPreWrap, {CssValueId::kPreserve, CssValueId::kWrap}},
    {CssValueId::kBreakSpaces, {CssValueId::kBreakSpaces, CssValueId::kWrap}},
};

}  // namespace

std::optional<WhiteSpaceLonghands> WhiteSpaceLonghandsOf(CssValueId keyword) {
  const auto* const found = std::ranges::find(kKeywords, keyword, &Keyword::id);
  return found == std::end(kKeywords) ? std::nullopt
                                      : std::optional(found->longhands);
}

std::optional<CssValueId> WhiteSpaceKeywordOf(
    const WhiteSpaceLonghands& longhands) {
  const auto* const found =
      std::ranges::find(kKeywords, longhands, &Keyword::longhands);
  return found == std::end(kKeywords) ? std::nullopt : std::optional(found->id);
}

}  // namespace mitto
