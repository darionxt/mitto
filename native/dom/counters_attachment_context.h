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
// The counters that are in scope on a walk through a document, for counter()
// and counters().
//
// Upstream: third_party/blink/renderer/core/css/counters_attachment_context.h
// Upstream: third_party/blink/renderer/core/css/counters_attachment_context.cc
// Upstream: third_party/blink/renderer/core/style/counter_directives.h

#ifndef MITTO_DOM_COUNTERS_ATTACHMENT_CONTEXT_H_
#define MITTO_DOM_COUNTERS_ATTACHMENT_CONTEXT_H_

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/raw_ptr_exclusion.h"
#include "base/memory/stack_allocated.h"

namespace mitto {

class ComputedStyle;
class Element;

// The walk goes through the elements that have a box in the order of the flat
// tree with its pseudo-elements, and enters each before it enters what is in
// it. The tree does not change meanwhile.
class CountersAttachmentContext {
  STACK_ALLOCATED();

 public:
  // An <li> takes its `value` only once it has its box, so that a walk that
  // attaches the document does without.
  explicit CountersAttachmentContext(bool is_attaching);
  CountersAttachmentContext(const CountersAttachmentContext&) = delete;
  CountersAttachmentContext& operator=(const CountersAttachmentContext&) =
      delete;
  ~CountersAttachmentContext();

  // EnterObject(): does what the element says about counters.
  void EnterElement(const Element& element);
  // LeaveObject(), after everything in the element was left.
  void LeaveElement(const Element& element);

  // The values of the counters of the name that `element` sees, which was the
  // last to be entered, from the innermost on. There is 0 if it sees none, and
  // the innermost alone for `only_last`.
  std::vector<int> GetCounterValues(const Element& element,
                                    std::u16string_view counter_name,
                                    bool only_last);

 private:
  struct CounterEntry {
    // The one that created it, or null for a boundary of style containment. The
    // tree that the walk goes through holds it.
    RAW_PTR_EXCLUSION const Element* element = nullptr;
    int value = 0;
  };
  // The innermost is the last.
  using CounterStack = std::vector<CounterEntry>;

  // A change of the innermost counter, or of a new one.
  struct Change {
    // Whether `value` takes the place of the old one, or else adds to it.
    bool is_set = false;
    int value = 0;
  };

  void CreateCounter(const Element& element,
                     std::u16string_view counter_name,
                     int value);
  void RemoveStaleCounters(const Element& element,
                           std::u16string_view counter_name);
  void RemoveCounterIfAncestorExists(const Element& element,
                                     std::u16string_view counter_name);
  void UpdateCounterValue(const Element& element,
                          std::u16string_view counter_name,
                          const Change& change);
  void MaybeCreateListItemCounter(const Element& element);
  void EnterStyleContainmentScope();
  void LeaveStyleContainmentScope();

  const bool is_attaching_;
  std::map<std::u16string, CounterStack, std::less<>> counters_;
};

// Whether the style resets, increments or sets a counter.
bool HasCounterDirectives(const ComputedStyle& style);
// ComputedStyle::CounterDirectivesEqual(). Two counters of the computed values
// are equal only if they are the same object, as in Blink.
bool CounterDirectivesAreEqual(const ComputedStyle& a, const ComputedStyle& b);

}  // namespace mitto

#endif  // MITTO_DOM_COUNTERS_ATTACHMENT_CONTEXT_H_
