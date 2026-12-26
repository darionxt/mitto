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
//
// What content puts in the place of an element's own content or in a
// pseudo-element: https://drafts.csswg.org/css-content/#content-property
//
// Upstream: third_party/blink/renderer/core/style/content_data.h

#ifndef MITTO_STYLE_CONTENT_DATA_H_
#define MITTO_STYLE_CONTENT_DATA_H_

#include <string>
#include <variant>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_counter_content_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/style_image.h"
#include "mitto/style/style_tree_id.h"

namespace mitto {

// What none or a list gives; a style has none of this for normal.
class ContentData : public base::RefCounted<ContentData> {
 public:
  using Image = scoped_refptr<const StyleImage>;
  using Counter = scoped_refptr<const CssCounterContentValue>;
  // A quote is the keyword that asks for it, such as kOpenQuote.
  using Item = std::variant<std::u16string, CssValueId, Image, Counter>;
  using Items = std::vector<Item>;

  // none
  ContentData();
  // `items` is not empty. `alt_items` are strings and counters. The names of
  // counter styles are of `tree`.
  ContentData(Items items, Items alt_items, StyleTreeId tree);
  ContentData(const ContentData&) = delete;
  ContentData& operator=(const ContentData&) = delete;

  bool operator==(const ContentData& other) const;

  bool IsNone() const { return items_.empty(); }
  // ShouldUseContentDataForElement(): one image, with or without alternative
  // text, which takes the place of an element whose content it is.
  bool IsOneImage() const {
    return items_.size() == 1 && std::holds_alternative<Image>(items_.front());
  }
  const Items& GetItems() const { return items_; }
  // The text in place of the others for those who do not see them.
  const Items& AltItems() const { return alt_items_; }
  StyleTreeId Tree() const { return tree_; }

 private:
  friend class base::RefCounted<ContentData>;
  ~ContentData();

  const Items items_;
  const Items alt_items_;
  const StyleTreeId tree_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CONTENT_DATA_H_
