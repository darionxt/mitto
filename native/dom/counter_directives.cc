// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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

#include "mitto/dom/counter_directives.h"

#include <stdint.h>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/numerics/clamped_math.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// Calls `callback` with the name and the number of each counter in the computed
// value of one of the three properties, which is null for `none`.
template <typename Callback>
void ForEachCounter(const CssValue* list, Callback callback) {
  if (!list) {
    return;
  }
  for (const scoped_refptr<const CssValue>& item : To<CssValueList>(*list)) {
    const auto& counter = To<CssCounterValue>(*item);
    const std::optional<double> value = counter.Value().GetValueIfKnown();
    CHECK(value);
    callback(counter.Identifier().Value(), base::saturated_cast<int>(*value));
  }
}

}  // namespace

int CounterDirectives::CombinedValue() const {
  // If there is a counter-set, it overrides over values.
  // https://drafts.csswg.org/css-lists-3/#auto-numbering
  if (set) {
    return *set;
  }
  return base::saturated_cast<int>(int64_t{reset.value_or(0)} +
                                   increment.value_or(0));
}

CounterDirectiveMap CounterDirectivesOf(const ComputedStyle& style) {
  CounterDirectiveMap directives;
  ForEachCounter(style.CounterResetList(),
                 [&](const std::u16string& name, int value) {
                   directives[name].reset = value;
                 });
  ForEachCounter(style.CounterIncrementList(),
                 [&](const std::u16string& name, int value) {
                   std::optional<int>& sum = directives[name].increment;
                   sum = base::ClampAdd(sum.value_or(0), value);
                 });
  ForEachCounter(style.CounterSetList(),
                 [&](const std::u16string& name, int value) {
                   directives[name].set = value;
                 });
  return directives;
}

bool HasCounterDirectives(const ComputedStyle& style) {
  return style.CounterResetList() || style.CounterIncrementList() ||
         style.CounterSetList();
}

bool CounterDirectivesAreEqual(const ComputedStyle& a, const ComputedStyle& b) {
  return CounterDirectivesOf(a) == CounterDirectivesOf(b);
}

}  // namespace mitto
