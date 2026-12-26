// Copyright 2024 The Chromium Authors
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
// Upstream: third_party/blink/renderer/core/css/counters_attachment_context.cc
// Upstream: third_party/blink/renderer/core/style/counter_directives.h

#include "mitto/dom/counters_attachment_context.h"

#include <limits>
#include <optional>
#include <ranges>
#include <utility>

#include "base/check.h"
#include "base/numerics/checked_math.h"
#include "base/numerics/clamped_math.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_olist_element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/list_item_ordinal.h"
#include "mitto/dom/node.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_pseudo_id.h"

namespace mitto {

namespace {

namespace traversal = layout_tree_builder_traversal;

constexpr std::u16string_view kListItem = u"list-item";

// What `counter-reset`, `counter-increment` and `counter-set` of an element
// say about one counter.
struct CounterDirectives {
  friend bool operator==(const CounterDirectives&,
                         const CounterDirectives&) = default;

  bool HasSetOrReset() const { return set || reset; }

  int CombinedValue() const {
    // If there is a counter-set, it overrides over values.
    // https://drafts.csswg.org/css-lists-3/#auto-numbering
    if (set) {
      return *set;
    }
    return base::saturated_cast<int>(int64_t{reset.value_or(0)} +
                                     increment.value_or(0));
  }

  std::optional<int> reset;
  std::optional<int> increment;
  std::optional<int> set;
};

using CounterDirectiveMap =
    std::map<std::u16string, CounterDirectives, std::less<>>;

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

CounterDirectiveMap DirectivesOf(const ComputedStyle& style) {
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

// Counters are forbidden from all other pseudo elements.
bool IsForbiddenForCounter(PseudoId style_type) {
  switch (style_type) {
    case kPseudoIdNone:
    case kPseudoIdCheckMark:
    case kPseudoIdBefore:
    case kPseudoIdAfter:
    case kPseudoIdExpandIcon:
    case kPseudoIdPickerIcon:
    case kPseudoIdInterestButton:
    case kPseudoIdMarker:
    case kPseudoIdScrollMarkerGroup:
    case kPseudoIdScrollMarker:
      return false;
    default:
      return true;
  }
}

// What `element` says about counters by itself: nothing for a box of text
// other than a line break, such as the one of <wbr>.
CounterDirectiveMap DirectivesOf(const Element& element) {
  const LayoutObject& box = *element.GetLayoutObject();
  return (box.IsText() && !box.IsBR()) ||
                 IsForbiddenForCounter(box.Style().StyleType())
             ? CounterDirectiveMap()
             : DirectivesOf(box.Style());
}

bool ElementGeneratesListItemCounter(const Element& element) {
  return element.HasHTMLTagName(u"ol") || element.HasHTMLTagName(u"ul") ||
         element.HasHTMLTagName(u"li") || element.HasHTMLTagName(u"menu") ||
         element.HasHTMLTagName(u"dir");
}

bool IsAncestorOf(const Element& ancestor, const Element& descendant) {
  for (const Element* parent = traversal::ParentElement(descendant); parent;
       parent = traversal::ParentElement(*parent)) {
    if (parent == &ancestor) {
      return true;
    }
  }
  return false;
}

// LayoutTreeBuilderTraversal::LayoutParentElement().
const Element* LayoutParentElement(const Element& element) {
  const Node* const parent = traversal::LayoutParent(element);
  return parent && parent->IsElementNode() ? static_cast<const Element*>(parent)
                                           : nullptr;
}

}  // namespace

CountersAttachmentContext::CountersAttachmentContext(bool is_attaching)
    : is_attaching_(is_attaching) {}

CountersAttachmentContext::~CountersAttachmentContext() = default;

void CountersAttachmentContext::EnterElement(const Element& element) {
  const CounterDirectiveMap directive_map = DirectivesOf(element);
  for (const auto& [counter_name, directives] : directive_map) {
    // First, there might be some counters on stack that are stale, remove
    // those (e.g. remove counters whose parent is not ancestors from stack).
    RemoveStaleCounters(element, counter_name);
    // Reset counter always creates counter. Otherwise, the last counter on the
    // stack changes, or a new one if there are no counters on it.
    if (directives.reset) {
      CreateCounter(element, counter_name, directives.CombinedValue());
    } else {
      UpdateCounterValue(element, counter_name,
                         {.is_set = directives.HasSetOrReset(),
                          .value = directives.CombinedValue()});
    }
  }
  // If there were no explicit counter related property set for `list-item`
  // counter, maybe we need to create implicit one.
  if (ElementGeneratesListItemCounter(element) &&
      !directive_map.contains(kListItem)) {
    MaybeCreateListItemCounter(element);
  }

  // Create style containment boundary if the element has contains style.
  // Doing it after counters creation as the element itself is not included
  // in the style containment scope.
  if (element.GetLayoutObject()->Style().ContainsStyle()) {
    EnterStyleContainmentScope();
  }
}

void CountersAttachmentContext::LeaveElement(const Element& element) {
  // Remove style containment boundary if the element has contains style.
  // Doing it here as reverse to EnterElement().
  if (element.GetLayoutObject()->Style().ContainsStyle()) {
    LeaveStyleContainmentScope();
  }
  const CounterDirectiveMap directive_map = DirectivesOf(element);
  for (const auto& [counter_name, directives] : directive_map) {
    // Remove self from stack if previous counter on stack is ancestor to
    // self. This is done since we should always inherit from ancestor first,
    // and in the case described, all next elements would inherit ancestor
    // instead of self, so remove self.
    if (directives.reset) {
      RemoveCounterIfAncestorExists(element, counter_name);
    }
  }
  // If there were no explicit counter related property set for `list-item`
  // counter, maybe we need to remove implicit one.
  if (ElementGeneratesListItemCounter(element) &&
      !directive_map.contains(kListItem)) {
    RemoveCounterIfAncestorExists(element, kListItem);
  }
}

// Check if we need to create implicit list-item counter.
void CountersAttachmentContext::MaybeCreateListItemCounter(
    const Element& element) {
  RemoveStaleCounters(element, kListItem);
  if (list_item_ordinal::IsListItem(element)) {
    if (const std::optional<int> explicit_value =
            is_attaching_ ? std::nullopt
                          : list_item_ordinal::ExplicitValue(element)) {
      CreateCounter(element, kListItem, *explicit_value);
      return;
    }
    UpdateCounterValue(
        element, kListItem,
        {.value =
             list_item_ordinal::IsInReversedOrderedList(element) ? -1 : 1});
    return;
  }
  if (element.HasHTMLTagName(u"ol")) {
    const auto& list = static_cast<const HTMLOListElement&>(element);
    CreateCounter(
        element, kListItem,
        base::ClampAdd(list_item_ordinal::InitialCounter(list, is_attaching_),
                       list.FindAttribute(u"reversed") ? 1 : -1));
    return;
  }
  if (!element.HasHTMLTagName(u"li")) {
    CreateCounter(element, kListItem, 0);
  }
}

std::vector<int> CountersAttachmentContext::GetCounterValues(
    const Element& element,
    std::u16string_view counter_name,
    bool only_last) {
  RemoveStaleCounters(element, counter_name);
  std::vector<int> values;
  const auto stack = counters_.find(counter_name);
  if (stack != counters_.end()) {
    for (const CounterEntry& entry : std::views::reverse(stack->second)) {
      // counter() and counters() can cross style containment boundaries.
      if (!entry.element) {
        continue;
      }
      values.push_back(entry.value);
      if (only_last) {
        break;
      }
    }
  }
  if (values.empty()) {
    values.push_back(0);
  }
  return values;
}

// Push the counter on stack or create stack if there is none.
// Also, per https://drafts.csswg.org/css-lists/#instantiating-counters: If
// innermost counter's originating element is `element` or a previous sibling of
// `element`, remove innermost counter from counters.
void CountersAttachmentContext::CreateCounter(const Element& element,
                                              std::u16string_view counter_name,
                                              int value) {
  CounterStack& stack = counters_[std::u16string(counter_name)];
  if (!stack.empty() && stack.back().element &&
      LayoutParentElement(*stack.back().element) ==
          LayoutParentElement(element)) {
    stack.pop_back();
  }
  stack.push_back({.element = &element, .value = value});
}

// Remove counters parent is not ancestor of current element from stack,
// meaning that we left the scope of such counter already, e.g.:
//        ()
//    ()--------(S)
// (R)-(I)-()
// R will create and put on stack counter;
// I will use it from stack, but when we visit the next sibling of I,
// we don't remove R from stack, even we leave its scope, as we would have
// to check every last child in the tree if there were any counters created
// on this level. Instead, once we reach S we pop all stale counters from stack,
// here R will be removed from stack.
void CountersAttachmentContext::RemoveStaleCounters(
    const Element& element,
    std::u16string_view counter_name) {
  const auto found = counters_.find(counter_name);
  if (found == counters_.end()) {
    return;
  }
  CounterStack& stack = found->second;
  // If we hit style containment boundary, stop.
  while (!stack.empty() && stack.back().element) {
    // We pop all elements whose parent is not ancestor of `element`.
    const Element* const parent = LayoutParentElement(*stack.back().element);
    if (!parent || IsAncestorOf(*parent, element)) {
      break;
    }
    stack.pop_back();
  }
}

// When leaving the element that created counter we might want to
// pop it from stack, if previous counter on stack is ancestor of it.
// This is done because we should always inherit counters from ancestor first,
// so, if the previous counter is ancestor to the last one, the last one will
// never be inherited, remove it.
void CountersAttachmentContext::RemoveCounterIfAncestorExists(
    const Element& element,
    std::u16string_view counter_name) {
  const auto found = counters_.find(counter_name);
  // Don't remove the last on stack counter or style containment boundary.
  if (found == counters_.end() || found->second.size() < 2) {
    return;
  }
  CounterStack& stack = found->second;
  // Also don't remove if the last counter's originating element is not
  // `element`.
  if (stack.back().element != &element) {
    return;
  }
  const Element* const previous_element = stack[stack.size() - 2].element;
  if (!previous_element) {
    return;
  }
  // If previous element is ancestor to current element or previous element is
  // previous sibling of an ancestor to current element, remove last counter
  // from stack, as it will never be inherited, since we always inherit from
  // ancestor first, so previous counter will always be inherited instead of
  // last one.
  if (IsAncestorOf(*previous_element, element)) {
    stack.pop_back();
    return;
  }
  const Element* const parent = LayoutParentElement(*previous_element);
  if (parent && IsAncestorOf(*parent, element) &&
      parent != LayoutParentElement(element)) {
    stack.pop_back();
  }
}

// Update the value of last on stack counter or create a new one, if there
// is no last counter on stack.
void CountersAttachmentContext::UpdateCounterValue(
    const Element& element,
    std::u16string_view counter_name,
    const Change& change) {
  const auto found = counters_.find(counter_name);
  // If the stack is empty or the last element on stack is style containment
  // boundary, create and push counter on stack.
  if (found == counters_.end() || found->second.empty() ||
      !found->second.back().element) {
    CreateCounter(element, counter_name, change.value);
    return;
  }
  int& value = found->second.back().value;
  if (change.is_set) {
    value = change.value;
  } else {
    // An increment that would overflow the counter does nothing.
    value = base::CheckAdd(value, change.value).ValueOrDefault(value);
  }
}

void CountersAttachmentContext::EnterStyleContainmentScope() {
  // Push a style containment boundary to each existing stack.
  // Note: if there will be counters with new counter_name created later,
  // it still will work correctly as we will remove all counters until
  // counter stack is empty, when we will leave style containment scope.
  for (auto& [counter_name, stack] : counters_) {
    stack.emplace_back();
  }
}

void CountersAttachmentContext::LeaveStyleContainmentScope() {
  // Pop counters until the stack is empty (happens if we created a counter with
  // a previously unseen counter_name after we entered style containment scope)
  // or a boundary is the last on stack (we reached the style containment
  // boundary).
  for (auto& [counter_name, stack] : counters_) {
    while (!stack.empty() && stack.back().element) {
      stack.pop_back();
    }
    if (!stack.empty()) {
      stack.pop_back();
    }
  }
}

bool HasCounterDirectives(const ComputedStyle& style) {
  return style.CounterResetList() || style.CounterIncrementList() ||
         style.CounterSetList();
}

bool CounterDirectivesAreEqual(const ComputedStyle& a, const ComputedStyle& b) {
  return DirectivesOf(a) == DirectivesOf(b);
}

}  // namespace mitto
