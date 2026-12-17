// Copyright (C) 2011 Nokia Inc. All rights reserved.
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
//
// The quotation marks of the quotes property.
//
// Upstream: third_party/blink/renderer/platform/text/quotes_data.h
// Upstream: third_party/blink/renderer/platform/text/quotes_data.cc

#ifndef MITTO_STYLE_QUOTES_DATA_H_
#define MITTO_STYLE_QUOTES_DATA_H_

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/ref_counted.h"

namespace mitto {

class QuotesData : public base::RefCounted<QuotesData> {
 public:
  // An opening mark and its closing one.
  using Pair = std::pair<std::u16string, std::u16string>;

  // By depth, from the outermost. none has no pairs.
  explicit QuotesData(std::vector<Pair> pairs);
  QuotesData(const QuotesData&) = delete;
  QuotesData& operator=(const QuotesData&) = delete;

  bool operator==(const QuotesData& other) const {
    return pairs_ == other.pairs_;
  }

  const std::vector<Pair>& Pairs() const { return pairs_; }

  // The mark for a quote inside `depth` others, where the last pair goes on for
  // every deeper one. A depth under 0, of a close with no open, has no mark.
  std::u16string_view GetOpenQuote(int depth) const;
  std::u16string_view GetCloseQuote(int depth) const;

 private:
  friend class base::RefCounted<QuotesData>;
  ~QuotesData();

  const Pair* PairAt(int depth) const;

  const std::vector<Pair> pairs_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_QUOTES_DATA_H_
