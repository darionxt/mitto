// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2010 Apple Inc. All rights reserved.
// Copyright (C) 2006, 2007, 2010 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/list_item_ordinal.cc
// Upstream: third_party/blink/renderer/core/html/html_olist_element.h
// Upstream: third_party/blink/renderer/core/html/html_li_element.cc

#include "mitto/dom/list_item_ordinal.h"

#include <stdint.h>

#include <string>

#include "base/check.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/dom/counter_directives.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_olist_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/list/layout_inline_list_item.h"
#include "mitto/layout/list/layout_list_item.h"
#include "mitto/layout/list/list_marker.h"
#include "mitto/style/computed_style.h"

namespace mitto::list_item_ordinal {

namespace {

namespace traversal = layout_tree_builder_traversal;

const Element* AsElement(const Node* node) {
  return node && node->IsElementNode() ? static_cast<const Element*>(node)
                                       : nullptr;
}

const HTMLOListElement* AsOrderedList(const Node* node) {
  const Element* const element = AsElement(node);
  return element && element->HasHTMLTagName(u"ol")
             ? static_cast<const HTMLOListElement*>(element)
             : nullptr;
}

bool IsReversed(const HTMLOListElement& list) {
  return list.FindAttribute(u"reversed");
}

// How many items in `parent` are of the list that `parent` is in, or is.
int CountItems(const Element& parent) {
  int count = 0;
  for (const Node* const child : traversal::Children(parent)) {
    const Element* const element = AsElement(child);
    // The items of a list in it are not of this one.
    if (element && !IsListOwner(*element)) {
      count += IsListItem(*element) + CountItems(*element);
    }
  }
  return count;
}

}  // namespace

bool IsListItem(const Node& node) {
  const LayoutObject* const box = node.GetLayoutObject();
  return box && box->IsListItem();
}

bool IsListOwner(const Node& node) {
  // Counters must not cross the list owner, which can be either <ol>, <ul>,
  // or <menu> element and should produce a CSS box. Additionally, counters
  // should not cross elements that have style containment, hence we pretend
  // such elements are list owners for the purposes of calculating ordinal
  // values.
  // See https://html.spec.whatwg.org/#the-li-element and
  // https://drafts.csswg.org/css-contain-2/#containment-style for more details.
  const LayoutObject* const box = node.GetLayoutObject();
  if (!box) {
    return false;
  }
  const Element* const element = AsElement(&node);
  return (element &&
          (element->HasHTMLTagName(u"ul") || element->HasHTMLTagName(u"ol") ||
           element->HasHTMLTagName(u"menu"))) ||
         box->Style().ContainsStyle();
}

const Node* EnclosingList(const Node& item) {
  const Node* const first_node = traversal::Parent(item);
  for (const Node* parent = first_node; parent;
       parent = traversal::Parent(*parent)) {
    if (IsListOwner(*parent)) {
      return parent;
    }
  }
  return first_node;
}

bool IsInReversedOrderedList(const Node& item) {
  const HTMLOListElement* const list = AsOrderedList(EnclosingList(item));
  return list && IsReversed(*list);
}

std::optional<int> ExplicitValue(const Element& item) {
  const std::u16string* const value =
      item.HasHTMLTagName(u"li") ? item.FindAttribute(u"value") : nullptr;
  return value ? ParseHTMLInteger(*value) : std::nullopt;
}

int InitialCounter(const HTMLOListElement& list, bool is_attaching) {
  const std::u16string* const start = list.FindAttribute(u"start");
  if (const std::optional<int> value =
          start ? ParseHTMLInteger(*start) : std::nullopt) {
    return *value;
  }
  if (!IsReversed(list)) {
    return 1;
  }
  return is_attaching ? 0 : CountItems(list);
}

Numbering::Numbering() = default;

Numbering::~Numbering() = default;

int Numbering::Number(const Element& item) {
  DCHECK(IsListItem(item));
  // ListItemOrdinal::CalcValue().
  const Node* const list = EnclosingList(item);
  const auto [last, is_first] = last_numbers_.try_emplace(list, 0);
  const HTMLOListElement* const ordered_list = AsOrderedList(list);
  const int default_step = ordered_list && IsReversed(*ordered_list) ? -1 : 1;

  const CounterDirectiveMap all_directives =
      CounterDirectivesOf(item.GetLayoutObject()->Style());
  const auto it = all_directives.find(kListItemCounter);
  const CounterDirectives directives =
      it == all_directives.end() ? CounterDirectives() : it->second;
  // ListItemOrdinal::SetExplicitValue(), which Blink calls when the attribute
  // changes and when the item gets its box.
  const std::optional<int> explicit_value = ExplicitValue(item);
  LayoutObject& box = *item.GetLayoutObject();
  auto* const list_item = DynamicTo<LayoutListItem>(&box);
  ListItemValue& value =
      list_item ? list_item->Value() : To<LayoutInlineListItem>(box).Value();
  if (value.value != explicit_value) {
    value = {explicit_value, /*is_number=*/explicit_value && !directives.set};
  }

  if (value.is_number) {
    last->second = *explicit_value;
  } else if (directives.set) {
    last->second = *directives.set;
  } else if (explicit_value) {
    last->second = *explicit_value;
  } else {
    const int step =
        directives.increment ? directives.CombinedValue() : default_step;
    int64_t base = last->second;
    if (is_first && ordered_list) {
      base = int64_t{InitialCounter(*ordered_list)} - default_step;
    }
    last->second = base::saturated_cast<int>(base + step);
  }
  return last->second;
}

}  // namespace mitto::list_item_ordinal
