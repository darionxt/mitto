// Copyright (C) 2013 Google Inc. All rights reserved.
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc

#include "mitto/style/style_anchor_types.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "base/check.h"

namespace mitto {

namespace {

// The keywords of a side: for the side alone, and for what lies from the center
// to it.
struct SideKeywords {
  PositionAreaRegion side;
  bool is_start;
  CssValueId keyword;
  CssValueId span_keyword;
};

constexpr SideKeywords kSides[] = {
    {PositionAreaRegion::kStart, true, CssValueId::kStart,
     CssValueId::kSpanStart},
    {PositionAreaRegion::kEnd, false, CssValueId::kEnd, CssValueId::kSpanEnd},
    {PositionAreaRegion::kSelfStart, true, CssValueId::kSelfStart,
     CssValueId::kSpanSelfStart},
    {PositionAreaRegion::kSelfEnd, false, CssValueId::kSelfEnd,
     CssValueId::kSpanSelfEnd},
    {PositionAreaRegion::kInlineStart, true, CssValueId::kInlineStart,
     CssValueId::kSpanInlineStart},
    {PositionAreaRegion::kInlineEnd, false, CssValueId::kInlineEnd,
     CssValueId::kSpanInlineEnd},
    {PositionAreaRegion::kSelfInlineStart, true, CssValueId::kSelfInlineStart,
     CssValueId::kSpanSelfInlineStart},
    {PositionAreaRegion::kSelfInlineEnd, false, CssValueId::kSelfInlineEnd,
     CssValueId::kSpanSelfInlineEnd},
    {PositionAreaRegion::kBlockStart, true, CssValueId::kBlockStart,
     CssValueId::kSpanBlockStart},
    {PositionAreaRegion::kBlockEnd, false, CssValueId::kBlockEnd,
     CssValueId::kSpanBlockEnd},
    {PositionAreaRegion::kSelfBlockStart, true, CssValueId::kSelfBlockStart,
     CssValueId::kSpanSelfBlockStart},
    {PositionAreaRegion::kSelfBlockEnd, false, CssValueId::kSelfBlockEnd,
     CssValueId::kSpanSelfBlockEnd},
    {PositionAreaRegion::kTop, true, CssValueId::kTop, CssValueId::kSpanTop},
    {PositionAreaRegion::kBottom, false, CssValueId::kBottom,
     CssValueId::kSpanBottom},
    {PositionAreaRegion::kLeft, true, CssValueId::kLeft, CssValueId::kSpanLeft},
    {PositionAreaRegion::kRight, false, CssValueId::kRight,
     CssValueId::kSpanRight},
    {PositionAreaRegion::kXStart, true, CssValueId::kXStart,
     CssValueId::kSpanXStart},
    {PositionAreaRegion::kXEnd, false, CssValueId::kXEnd,
     CssValueId::kSpanXEnd},
    {PositionAreaRegion::kYStart, true, CssValueId::kYStart,
     CssValueId::kSpanYStart},
    {PositionAreaRegion::kYEnd, false, CssValueId::kYEnd,
     CssValueId::kSpanYEnd},
    {PositionAreaRegion::kSelfXStart, true, CssValueId::kSelfXStart,
     CssValueId::kSpanSelfXStart},
    {PositionAreaRegion::kSelfXEnd, false, CssValueId::kSelfXEnd,
     CssValueId::kSpanSelfXEnd},
    {PositionAreaRegion::kSelfYStart, true, CssValueId::kSelfYStart,
     CssValueId::kSpanSelfYStart},
    {PositionAreaRegion::kSelfYEnd, false, CssValueId::kSelfYEnd,
     CssValueId::kSpanSelfYEnd},
};

}  // namespace

StyleNameList::StyleNameList(std::vector<std::u16string> names)
    : names_(std::move(names)) {}
StyleNameList::~StyleNameList() = default;

StyleNameScope::StyleNameScope(Type type) : type_(type) {
  DCHECK(type != Type::kNames);
}
StyleNameScope::StyleNameScope(std::vector<std::u16string> names)
    : type_(Type::kNames), names_(std::move(names)) {}
StyleNameScope::StyleNameScope(const StyleNameScope&) = default;
StyleNameScope::StyleNameScope(StyleNameScope&&) = default;
StyleNameScope& StyleNameScope::operator=(const StyleNameScope&) = default;
StyleNameScope& StyleNameScope::operator=(StyleNameScope&&) = default;
StyleNameScope::~StyleNameScope() = default;

StyleKeywordOrName::StyleKeywordOrName(CssValueId keyword)
    : keyword_(keyword) {}
StyleKeywordOrName::StyleKeywordOrName(std::u16string name)
    : name_(std::move(name)) {}
StyleKeywordOrName::StyleKeywordOrName(const StyleKeywordOrName&) = default;
StyleKeywordOrName::StyleKeywordOrName(StyleKeywordOrName&&) = default;
StyleKeywordOrName& StyleKeywordOrName::operator=(const StyleKeywordOrName&) =
    default;
StyleKeywordOrName& StyleKeywordOrName::operator=(StyleKeywordOrName&&) =
    default;
StyleKeywordOrName::~StyleKeywordOrName() = default;

// static
PositionArea::Span PositionArea::Span::FromKeyword(CssValueId keyword) {
  switch (keyword) {
    case CssValueId::kSpanAll:
      return {PositionAreaRegion::kAll, PositionAreaRegion::kAll};
    case CssValueId::kCenter:
      return {PositionAreaRegion::kCenter, PositionAreaRegion::kCenter};
    case CssValueId::kAny:
      return {PositionAreaRegion::kAny, PositionAreaRegion::kAny};
    default:
      break;
  }
  const auto* const row =
      std::ranges::find_if(kSides, [keyword](const SideKeywords& side) {
        return side.keyword == keyword || side.span_keyword == keyword;
      });
  CHECK(row != std::end(kSides));
  if (row->keyword == keyword) {
    return {row->side, row->side};
  }
  return row->is_start ? Span{row->side, PositionAreaRegion::kCenter}
                       : Span{PositionAreaRegion::kCenter, row->side};
}

CssValueId PositionArea::Span::ToKeyword() const {
  if (start == end) {
    switch (start) {
      case PositionAreaRegion::kAll:
        return CssValueId::kSpanAll;
      case PositionAreaRegion::kCenter:
        return CssValueId::kCenter;
      case PositionAreaRegion::kAny:
        return CssValueId::kAny;
      default:
        break;
    }
  }
  const PositionAreaRegion side =
      start == PositionAreaRegion::kCenter ? end : start;
  const auto* const row = std::ranges::find(kSides, side, &SideKeywords::side);
  CHECK(row != std::end(kSides));
  return start == end ? row->keyword : row->span_keyword;
}

PositionTryFallback::PositionTryFallback() = default;
PositionTryFallback::PositionTryFallback(const PositionTryFallback&) = default;
PositionTryFallback::PositionTryFallback(PositionTryFallback&&) = default;
PositionTryFallback& PositionTryFallback::operator=(
    const PositionTryFallback&) = default;
PositionTryFallback& PositionTryFallback::operator=(PositionTryFallback&&) =
    default;
PositionTryFallback::~PositionTryFallback() = default;

PositionTryFallbacks::PositionTryFallbacks(
    std::vector<PositionTryFallback> fallbacks)
    : fallbacks_(std::move(fallbacks)) {}
PositionTryFallbacks::~PositionTryFallbacks() = default;

}  // namespace mitto
