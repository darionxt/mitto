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
//
// What an element's `counter-reset`, `counter-increment` and `counter-set` say.
//
// Upstream: third_party/blink/renderer/core/style/counter_directives.h

#ifndef MITTO_DOM_COUNTER_DIRECTIVES_H_
#define MITTO_DOM_COUNTER_DIRECTIVES_H_

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace mitto {

class ComputedStyle;

// The counter of list items, which counts by itself.
inline constexpr std::u16string_view kListItemCounter = u"list-item";

// What they say about one counter.
struct CounterDirectives {
  friend bool operator==(const CounterDirectives&,
                         const CounterDirectives&) = default;

  bool HasSetOrReset() const { return set || reset; }

  int CombinedValue() const;

  std::optional<int> reset;
  std::optional<int> increment;
  std::optional<int> set;
};

using CounterDirectiveMap =
    std::map<std::u16string, CounterDirectives, std::less<>>;

// By the names of the counters.
CounterDirectiveMap CounterDirectivesOf(const ComputedStyle& style);

// Whether the style resets, increments or sets a counter.
bool HasCounterDirectives(const ComputedStyle& style);
// ComputedStyle::CounterDirectivesEqual(). Two counters of the computed values
// are equal only if they are the same object, as in Blink.
bool CounterDirectivesAreEqual(const ComputedStyle& a, const ComputedStyle& b);

}  // namespace mitto

#endif  // MITTO_DOM_COUNTER_DIRECTIVES_H_
