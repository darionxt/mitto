// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The ordinal values of list items:
// https://html.spec.whatwg.org/C/#ordinal-value
//
// Upstream: third_party/blink/renderer/core/html/list_item_ordinal.h
// Upstream: third_party/blink/renderer/core/html/list_item_ordinal.cc

#ifndef MITTO_DOM_LIST_ITEM_ORDINAL_H_
#define MITTO_DOM_LIST_ITEM_ORDINAL_H_

#include <optional>

namespace mitto {

class Element;
class HTMLOListElement;
class Node;

namespace list_item_ordinal {

// Whether the node's box is that of a list item.
bool IsListItem(const Node& node);
// Whether the items in `node` are numbered by themselves: one of HTML's lists
// with a box, or anything whose styles are contained.
bool IsListOwner(const Node& node);
// The list that an item belongs to with respect to the flat tree. Its parent
// counts as one if no element around it is a list.
const Node* EnclosingList(const Node& item);
bool IsInReversedOrderedList(const Node& item);
// The `value` attribute of an <li>.
std::optional<int> ExplicitValue(const Element& item);
// HTMLOListElement::InitialCounter(): the number of the first item, if it says
// nothing else. A reversed list counts its items, of which it has none yet
// while it `is_attaching`.
int InitialCounter(const HTMLOListElement& list, bool is_attaching = false);

}  // namespace list_item_ordinal

}  // namespace mitto

#endif  // MITTO_DOM_LIST_ITEM_ORDINAL_H_
