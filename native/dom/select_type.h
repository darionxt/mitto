// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// What a select does as a menu list or as a list box when an option is
// selected, as Blink's SelectType, MenuListSelectType and ListBoxSelectType
// have it: a menu list keeps the option as the one of its last change, which
// the select's selection algorithm reads. The rest of Blink's SelectType is
// the select's popup, its rendering and the user's input, which a Page does
// not have: a list box's active selection, which only keys and the mouse
// read, is not kept either.
//
// Upstream: third_party/blink/renderer/core/html/forms/select_type.cc

#ifndef MITTO_DOM_SELECT_TYPE_H_
#define MITTO_DOM_SELECT_TYPE_H_

#include "mitto/dom/html_select_element.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLOptionElement;

class SelectType : public cppgc::GarbageCollected<SelectType> {
 public:
  // One of the kind that `select` uses now.
  static SelectType* Create(HTMLSelectElement& select);

  virtual ~SelectType();

  virtual void Trace(cppgc::Visitor* visitor) const;

  // SelectOption() selected `element`, or none, with `flags`.
  virtual void DidSelectOption(HTMLOptionElement* element,
                               HTMLSelectElement::SelectOptionFlags flags) = 0;

 protected:
  explicit SelectType(HTMLSelectElement& select);

  cppgc::Member<HTMLSelectElement> select_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SELECT_TYPE_H_
