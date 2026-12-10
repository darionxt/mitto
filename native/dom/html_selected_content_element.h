// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The selectedcontent element, as Blink's HTMLSelectedContentElement: in a
// select, it holds copies of the children of the select's selected option,
// which the select makes as its selectedness changes, and which it makes
// itself as it comes into the select, or in a microtask once it moves. One
// inside an option, another selectedcontent or a select within its select
// copies nothing, which would loop. A select with the multiple attribute
// leaves it as it is, as Chrome 157 does without its experimental
// SelectedcontentMultiple, and the experimental selectedcontentelement
// attribute does not connect one either.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_selected_content_element.cc

#ifndef MITTO_DOM_HTML_SELECTED_CONTENT_ELEMENT_H_
#define MITTO_DOM_HTML_SELECTED_CONTENT_ELEMENT_H_

#include "mitto/dom/html_element.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLOptionElement;
class HTMLSelectElement;

class HTMLSelectedContentElement final : public HTMLElement {
 public:
  static HTMLSelectedContentElement* Create(Document& document);

  explicit HTMLSelectedContentElement(Document& document);
  ~HTMLSelectedContentElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  bool IsDisabled() const { return disabled_; }

  // CloneContentsFromOptionElement clones the contents of a single option
  // element into this selectedcontent element, which is used for select
  // elements without the multiple attribute.
  void CloneContentsFromOptionElement(const HTMLOptionElement* option);

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void DidNotifySubtreeInsertionsToDocument() override;
  void RemovedFrom(Node& insertion_point) override;
  void MovedFrom(Node& old_parent) override;

 private:
  void UpdateFromAncestorSelect();

  // When this is true, cloning is disabled.
  bool disabled_ = false;
  cppgc::Member<HTMLSelectElement> nearest_ancestor_select_;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_SELECTED_CONTENT_ELEMENT_H_
