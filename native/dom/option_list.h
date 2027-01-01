// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A select's options, as Blink's OptionList walks them: its option
// descendants in tree order, but those inside a datalist, a select, an
// option, an hr or an optgroup that is not the select's own, whose
// descendants it skips, as HTMLSelectElement's
// ShouldIgnoreDescendantsForElementTraversals() says. It walks the tree
// each time, as Blink's does, so it holds nothing while the tree changes.
//
// Upstream: third_party/blink/renderer/core/html/forms/option_list.cc

#ifndef MITTO_DOM_OPTION_LIST_H_
#define MITTO_DOM_OPTION_LIST_H_

#include <stddef.h>

#include "v8/include/cppgc/macros.h"

namespace mitto {

class HTMLOptionElement;
class HTMLSelectElement;

class OptionListIterator final {
  CPPGC_STACK_ALLOCATED();

 public:
  // An iterator at the select's first option, or at the end with
  // `at_end`.
  OptionListIterator(const HTMLSelectElement& select, bool at_end);

  HTMLOptionElement& operator*() const { return *current_; }
  HTMLOptionElement* operator->() const { return current_; }
  OptionListIterator& operator++();
  explicit operator bool() const { return current_; }
  bool operator==(const OptionListIterator& other) const {
    return current_ == other.current_;
  }

 private:
  // Advance(): the next option after `previous`, or the first for null.
  void Advance(const HTMLOptionElement* previous);

  const HTMLSelectElement* select_;
  HTMLOptionElement* current_ = nullptr;
};

class OptionList final {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit OptionList(const HTMLSelectElement& select) : select_(&select) {}

  OptionListIterator begin() const {
    return OptionListIterator(*select_, /*at_end=*/false);
  }
  OptionListIterator end() const {
    return OptionListIterator(*select_, /*at_end=*/true);
  }
  // How many options, counted by a walk of the tree.
  size_t size() const;
  bool Empty() const { return !begin(); }

 private:
  const HTMLSelectElement* select_;
};

}  // namespace mitto

#endif  // MITTO_DOM_OPTION_LIST_H_
