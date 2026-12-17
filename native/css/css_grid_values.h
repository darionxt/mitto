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
// The values of the grid properties that are more than lists of sizes:
// https://drafts.csswg.org/css-grid-2/
//
// Upstream: third_party/blink/renderer/core/css/css_bracketed_value_list.h
// Upstream: third_party/blink/renderer/core/css/css_grid_auto_repeat_value.h
// Upstream: third_party/blink/renderer/core/css/css_grid_integer_repeat_value.h
// Upstream: third_party/blink/renderer/core/css/css_grid_template_areas_value.h
// Upstream: third_party/blink/renderer/core/css/cssom_utils.h
// Upstream: third_party/blink/renderer/core/style/grid_area.h

#ifndef MITTO_CSS_CSS_GRID_VALUES_H_
#define MITTO_CSS_CSS_GRID_VALUES_H_

#include <stddef.h>

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto {

// How many tracks of a kind a grid has at most.
inline constexpr size_t kGridMaxTracks = 10'000'000;

// The names of a grid line, in square brackets.
class CssGridLineNamesValue final : public CssValueList {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kGridLineNames;
  }

  explicit CssGridLineNamesValue(Values values);

  std::u16string CssText() const override;

 private:
  ~CssGridLineNamesValue() override;
};

// A list of tracks, or of names, that repeats as often as it fits.
class CssGridAutoRepeatValue final : public CssValueList {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kGridAutoRepeat;
  }

  // `auto_repeat_id` is kAutoFill or kAutoFit.
  CssGridAutoRepeatValue(CssValueId auto_repeat_id, Values values);

  CssValueId AutoRepeatId() const { return auto_repeat_id_; }

  std::u16string CssText() const override;

 private:
  ~CssGridAutoRepeatValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId auto_repeat_id_;
};

// The same that repeats a number of times.
class CssGridIntegerRepeatValue final : public CssValueList {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kGridIntegerRepeat;
  }

  // It repeats `extra_clamp` times at most.
  CssGridIntegerRepeatValue(scoped_refptr<const CssPrimitiveValue> repetitions,
                            size_t extra_clamp,
                            Values values);

  // How often it repeats, before ClampRepetitions().
  const CssPrimitiveValue& Repetitions() const { return *repetitions_; }
  size_t ClampRepetitions(double repetitions) const;
  // Nullopt for a math function that depends on the element.
  std::optional<size_t> GetRepetitionsIfKnown() const;

  std::u16string CssText() const override;

 private:
  ~CssGridIntegerRepeatValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssPrimitiveValue> repetitions_;
  const size_t extra_clamp_;
};

// The grid lines from `start` to `end`, between which there are tracks.
struct CssGridSpan {
  // The lines within the limit of tracks, with a track between them.
  static CssGridSpan Clamped(size_t start, size_t end) {
    const size_t first = std::min(start, kGridMaxTracks - 1);
    return {first, std::clamp(end, first + 1, kGridMaxTracks)};
  }

  size_t start;
  size_t end;

  bool operator==(const CssGridSpan&) const = default;
};

struct CssGridArea {
  CssGridSpan rows;
  CssGridSpan columns;

  bool operator==(const CssGridArea&) const = default;
};

using CssNamedGridAreaMap = std::map<std::u16string, CssGridArea, std::less<>>;

class CssGridTemplateAreasValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kGridTemplateAreas;
  }

  CssGridTemplateAreasValue(CssNamedGridAreaMap areas,
                            size_t row_count,
                            size_t column_count);

  const CssNamedGridAreaMap& Areas() const { return areas_; }
  size_t RowCount() const { return row_count_; }
  size_t ColumnCount() const { return column_count_; }

  // For each row, the names of the areas that its cells are in, with "." for
  // none.
  std::vector<std::u16string> RowTexts() const;

  std::u16string CssText() const override;

 private:
  ~CssGridTemplateAreasValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssNamedGridAreaMap areas_;
  const size_t row_count_;
  const size_t column_count_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_GRID_VALUES_H_
