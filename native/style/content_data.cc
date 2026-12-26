// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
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

#include "mitto/style/content_data.h"

#include <algorithm>
#include <utility>

namespace mitto {

namespace {

bool AreEqual(const ContentData::Item& a, const ContentData::Item& b) {
  if (a.index() != b.index()) {
    return false;
  }
  if (const auto* const image = std::get_if<ContentData::Image>(&a)) {
    return **image == *std::get<ContentData::Image>(b);
  }
  if (const auto* const counter = std::get_if<ContentData::Counter>(&a)) {
    return **counter == *std::get<ContentData::Counter>(b);
  }
  return a == b;
}

}  // namespace

ContentData::ContentData() = default;

ContentData::ContentData(Items items, Items alt_items, StyleTreeId tree)
    : items_(std::move(items)), alt_items_(std::move(alt_items)), tree_(tree) {}

ContentData::~ContentData() = default;

bool ContentData::operator==(const ContentData& other) const {
  return tree_ == other.tree_ &&
         std::ranges::equal(items_, other.items_, AreEqual) &&
         std::ranges::equal(alt_items_, other.alt_items_, AreEqual);
}

}  // namespace mitto
