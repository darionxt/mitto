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
// The order in which a page sees the names of custom properties.
//
// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h

#ifndef MITTO_STYLE_VARIABLE_NAMES_H_
#define MITTO_STYLE_VARIABLE_NAMES_H_

#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"

namespace mitto {

// `names` in the order of Blink's hash table of them, which
// ComputedStyle::GetVariableNames() collects them in: the one of their hashes,
// but for names that meet in it. Blink's table gets those by their addresses,
// so their order changes from one load of a page to the next.
std::vector<std::u16string> InHashTableOrder(
    const std::set<std::u16string>& names);
// The same for `names` in the order that they went into the table, which says
// which of two whose hashes meet comes first, as in the table of the custom
// properties that a cascade has declarations of, or of the locals of a
// function.
std::vector<std::u16string_view> InHashTableOrderAsInserted(
    base::span<const std::u16string_view> names);

}  // namespace mitto

#endif  // MITTO_STYLE_VARIABLE_NAMES_H_
