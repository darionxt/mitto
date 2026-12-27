// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// What a select does as a menu list or as a list box when an option is
// selected and when the user presses a key in it, as Blink's SelectType,
// MenuListSelectType and ListBoxSelectType have it: a menu list keeps the
// option as the one of its last change, which the select's selection algorithm
// reads, and a list box its active selection, from the option where it began
// to the one where it ends. Each makes the select's shadow tree and says which
// slot in it takes which child. The rest of Blink's SelectType is the select's
// popup, which a Page never opens, so that nothing is ever in it, and the
// mouse. A list box does not scroll to its selection either.
//
// Upstream: third_party/blink/renderer/core/html/forms/select_type.cc
// Upstream: third_party/blink/renderer/core/html/forms/select_type.h

#ifndef MITTO_DOM_SELECT_TYPE_H_
#define MITTO_DOM_SELECT_TYPE_H_

#include <stdint.h>

#include "mitto/dom/html_select_element.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class Event;
class HTMLOptionElement;
class HTMLSlotElement;
class Node;
class ShadowRoot;

class SelectType : public cppgc::GarbageCollected<SelectType> {
 public:
  // One of the kind that `select` uses now.
  static SelectType* Create(HTMLSelectElement& select);

  virtual ~SelectType();

  virtual void Trace(cppgc::Visitor* visitor) const;

  // SelectOption() selected `element`, or none, with `flags`.
  virtual void DidSelectOption(HTMLOptionElement* element,
                               HTMLSelectElement::SelectOptionFlags flags) = 0;
  // `event` is at the select, whose boxes are up to date. Whether it is
  // handled.
  virtual bool DefaultEventHandler(Event& event) = 0;
  // `option` left the select.
  virtual void OptionRemoved(HTMLOptionElement& option) {}
  // The select loses the focus.
  virtual void DidBlur() = 0;
  // Keeps what is selected, so that a change after it is told by.
  virtual void SaveLastSelection() = 0;

  // Those of a list box, which a menu list does nothing for: the options that
  // were selected before the user went on, which the next choice may give
  // back, the change and input events of what changed since
  // SaveLastSelection(), and `option` as the active selection.
  virtual void SaveListboxActiveSelection() {}
  virtual void ListBoxOnChange() {}
  virtual void ClearLastOnChangeSelection() {}
  virtual void SetListBoxActiveSelection(HTMLOptionElement* option) {}
  // The user selects every option, if the select is multiple.
  virtual void SelectAll() {}

  // Puts what the select has in its shadow tree of the user agent's into
  // `root`, which is empty. It leaves out the popup in which Blink previews
  // what autofill would fill in.
  virtual void CreateShadowSubtree(ShadowRoot& root) = 0;
  bool HasCreatedShadowSubtree() const { return option_slot_ != nullptr; }
  // ManuallyAssignSlots(): the slot in there that takes `child`, or null.
  virtual HTMLSlotElement* SlotFor(const Node& child) const = 0;
  // UpdateTextStyleAndContent(): the label that a menu list shows may be
  // another one.
  virtual void UpdateText() {}
  // What shows that label, and what the options are in. Null for a list box.
  virtual Element* InnerElement() const;
  virtual Element* PopoverPickerElement() const;

 protected:
  enum SkipDirection { kSkipBackwards = -1, kSkipForwards = 1 };

  explicit SelectType(HTMLSelectElement& select);

  // Returns the 1st valid OPTION `skip` items from `list_index` in direction
  // `direction` if there is one.
  // Otherwise, it returns the valid OPTION closest to that boundary which is
  // past `list_index` if there is one.
  // Otherwise, it returns nullptr.
  // Valid means that it is enabled and visible.
  HTMLOptionElement* NextValidOption(int32_t list_index,
                                     SkipDirection direction,
                                     int32_t skip) const;
  HTMLOptionElement* NextSelectableOption(
      HTMLOptionElement* start_option) const;
  HTMLOptionElement* PreviousSelectableOption(
      HTMLOptionElement* start_option) const;
  HTMLOptionElement* FirstSelectableOption() const;
  HTMLOptionElement* LastSelectableOption() const;

  // Makes the slot for the options.
  HTMLSlotElement& CreateOptionSlot();
  HTMLSlotElement* option_slot() const { return option_slot_.Get(); }

  cppgc::Member<HTMLSelectElement> select_;

 private:
  cppgc::Member<HTMLSlotElement> option_slot_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SELECT_TYPE_H_
