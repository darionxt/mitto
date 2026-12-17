// Copyright (C) 2011 Nokia Inc.  All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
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

#include "mitto/style/quotes_data.h"

#include <algorithm>

namespace mitto {

QuotesData::QuotesData(std::vector<Pair> pairs) : pairs_(std::move(pairs)) {}

QuotesData::~QuotesData() = default;

std::u16string_view QuotesData::GetOpenQuote(int depth) const {
  const Pair* pair = PairAt(depth);
  return pair ? pair->first : std::u16string_view();
}

std::u16string_view QuotesData::GetCloseQuote(int depth) const {
  const Pair* pair = PairAt(depth);
  return pair ? pair->second : std::u16string_view();
}

const QuotesData::Pair* QuotesData::PairAt(int depth) const {
  if (depth < 0 || pairs_.empty()) {
    return nullptr;
  }
  return &pairs_[std::min(static_cast<size_t>(depth), pairs_.size() - 1)];
}

}  // namespace mitto
