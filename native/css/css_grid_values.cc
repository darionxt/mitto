// Copyright (C) 2013 Igalia, S.L. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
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
// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_bracketed_value_list.cc
// Upstream: third_party/blink/renderer/core/css/css_grid_auto_repeat_value.cc
// Upstream: third_party/blink/renderer/core/css/css_grid_integer_repeat_value.cc
// Upstream: third_party/blink/renderer/core/css/css_grid_template_areas_value.cc
// Upstream: third_party/blink/renderer/core/css/cssom_utils.cc

#include "mitto/css/css_grid_values.h"

#include <algorithm>
#include <functional>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"

namespace mitto {

CssGridLineNamesValue::CssGridLineNamesValue(Values values)
    : CssValueList(Type::kGridLineNames, Separator::kSpace, std::move(values)) {
}

CssGridLineNamesValue::~CssGridLineNamesValue() = default;

std::u16string CssGridLineNamesValue::CssText() const {
  return base::StrCat({u"[", CssValueList::CssText(), u"]"});
}

CssGridAutoRepeatValue::CssGridAutoRepeatValue(CssValueId auto_repeat_id,
                                               Values values)
    : CssValueList(Type::kGridAutoRepeat, Separator::kSpace, std::move(values)),
      auto_repeat_id_(auto_repeat_id) {
  DCHECK(auto_repeat_id == CssValueId::kAutoFill ||
         auto_repeat_id == CssValueId::kAutoFit);
}

CssGridAutoRepeatValue::~CssGridAutoRepeatValue() = default;

std::u16string CssGridAutoRepeatValue::CssText() const {
  return base::StrCat({u"repeat(",
                       base::ASCIIToUTF16(CssValueName(auto_repeat_id_)), u", ",
                       CssValueList::CssText(), u")"});
}

bool CssGridAutoRepeatValue::EqualsSameType(const CssValue& other) const {
  return auto_repeat_id_ == To<CssGridAutoRepeatValue>(other).auto_repeat_id_ &&
         CssValueList::EqualsSameType(other);
}

CssGridIntegerRepeatValue::CssGridIntegerRepeatValue(
    scoped_refptr<const CssPrimitiveValue> repetitions,
    size_t extra_clamp,
    Values values)
    : CssValueList(Type::kGridIntegerRepeat,
                   Separator::kSpace,
                   std::move(values)),
      repetitions_(std::move(repetitions)),
      extra_clamp_(extra_clamp) {}

CssGridIntegerRepeatValue::~CssGridIntegerRepeatValue() = default;

size_t CssGridIntegerRepeatValue::ClampRepetitions(double repetitions) const {
  return static_cast<size_t>(
      std::clamp(repetitions, 0.0,
                 static_cast<double>(std::min(kGridMaxTracks, extra_clamp_))));
}

std::optional<size_t> CssGridIntegerRepeatValue::GetRepetitionsIfKnown() const {
  const std::optional<double> repetitions = repetitions_->GetValueIfKnown();
  if (!repetitions) {
    return std::nullopt;
  }
  return ClampRepetitions(*repetitions);
}

std::u16string CssGridIntegerRepeatValue::CssText() const {
  return base::StrCat({u"repeat(", repetitions_->CssText(), u", ",
                       CssValueList::CssText(), u")"});
}

bool CssGridIntegerRepeatValue::EqualsSameType(const CssValue& other) const {
  return *repetitions_ == *To<CssGridIntegerRepeatValue>(other).repetitions_ &&
         CssValueList::EqualsSameType(other);
}

CssGridTemplateAreasValue::CssGridTemplateAreasValue(CssNamedGridAreaMap areas,
                                                     size_t row_count,
                                                     size_t column_count)
    : CssValue(Type::kGridTemplateAreas),
      areas_(std::move(areas)),
      row_count_(row_count),
      column_count_(column_count) {
  DCHECK(row_count_);
  DCHECK(column_count_);
}

CssGridTemplateAreasValue::~CssGridTemplateAreasValue() = default;

std::vector<std::u16string> CssGridTemplateAreasValue::RowTexts() const {
  // The areas that no row has reached, the next one last, and those that the
  // row is in.
  using Area = CssNamedGridAreaMap::value_type;
  std::vector<const Area*> waiting;
  std::vector<const Area*> active;
  waiting.reserve(areas_.size());
  for (const Area& area : areas_) {
    waiting.push_back(&area);
  }
  std::ranges::sort(waiting, std::ranges::greater(),
                    [](const Area* area) { return area->second.rows.start; });

  std::vector<std::u16string> texts;
  texts.reserve(row_count_);
  std::vector<std::u16string_view> names(column_count_);
  for (size_t row = 0; row < row_count_; ++row) {
    std::erase_if(active, [row](const Area* area) {
      return area->second.rows.end == row;
    });
    while (!waiting.empty() && waiting.back()->second.rows.start == row) {
      active.push_back(waiting.back());
      waiting.pop_back();
    }
    std::ranges::fill(names, u".");
    // Only past the limit of tracks can two areas hold the same cell. Blink
    // names the one that its hash table has first there.
    for (const Area* area : active) {
      const auto& [start, end] = area->second.columns;
      std::ranges::fill(base::span(names).subspan(start, end - start),
                        area->first);
    }
    texts.push_back(base::JoinString(names, u" "));
  }
  return texts;
}

std::u16string CssGridTemplateAreasValue::CssText() const {
  return base::StrCat({u"\"", base::JoinString(RowTexts(), u"\" \""), u"\""});
}

bool CssGridTemplateAreasValue::EqualsSameType(const CssValue& other) const {
  const auto& value = To<CssGridTemplateAreasValue>(other);
  return areas_ == value.areas_ && row_count_ == value.row_count_ &&
         column_count_ == value.column_count_;
}

}  // namespace mitto
