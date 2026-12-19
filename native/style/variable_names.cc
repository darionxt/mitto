// Copyright (C) 2005, 2006, 2007, 2008, 2011, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Levin <levin@chromium.org>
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
// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h

#include "mitto/style/variable_names.h"

#include <stddef.h>

#include <string_view>
#include <utility>

#include "mitto/string_hasher.h"

namespace mitto {

namespace {

// Null for a bucket without a name.
using Buckets = std::vector<const std::u16string_view*>;

void Insert(const std::u16string_view& name, Buckets& buckets) {
  const size_t mask = buckets.size() - 1;
  size_t index = HashWideString24(name) & mask;
  for (size_t probe_count = 1; buckets[index]; ++probe_count) {
    index = (index + probe_count) & mask;
  }
  buckets[index] = &name;
}

}  // namespace

std::vector<std::u16string> InHashTableOrder(
    const std::set<std::u16string>& names) {
  const std::vector<std::u16string_view> views(names.begin(), names.end());
  const std::vector<std::u16string_view> ordered =
      InHashTableOrderAsInserted(views);
  return std::vector<std::u16string>(ordered.begin(), ordered.end());
}

std::vector<std::u16string_view> InHashTableOrderAsInserted(
    base::span<const std::u16string_view> names) {
  // KeyTraits::kMinimumTableSize, and twice as many once half of them are full.
  Buckets buckets(8);
  size_t count = 0;
  for (const std::u16string_view& name : names) {
    Insert(name, buckets);
    if (++count * 2 >= buckets.size()) {
      Buckets larger(buckets.size() * 2);
      for (const std::u16string_view* const moved : buckets) {
        if (moved) {
          Insert(*moved, larger);
        }
      }
      buckets = std::move(larger);
    }
  }
  std::vector<std::u16string_view> ordered;
  ordered.reserve(names.size());
  for (const std::u16string_view* const name : buckets) {
    if (name) {
      ordered.push_back(*name);
    }
  }
  return ordered;
}

}  // namespace mitto
