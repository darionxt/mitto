// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_selected_content_element.cc

#include "mitto/dom/html_selected_content_element.h"

#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_selected_content_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_select_element.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Traversal<HTMLSelectElement>::FirstAncestor().
HTMLSelectElement* FirstAncestorSelect(const Node& node) {
  for (Node* ancestor = node.ParentNode(); ancestor;
       ancestor = ancestor->ParentNode()) {
    if (ancestor->IsElementNode() &&
        static_cast<Element*>(ancestor)->HasHTMLTagName(u"select")) {
      return static_cast<HTMLSelectElement*>(ancestor);
    }
  }
  return nullptr;
}

}  // namespace

// static
HTMLSelectedContentElement* HTMLSelectedContentElement::Create(
    Document& document) {
  return bindings::MakeGarbageCollected<HTMLSelectedContentElement>(document);
}

HTMLSelectedContentElement::HTMLSelectedContentElement(Document& document)
    : HTMLElement(document, u"selectedcontent") {}

HTMLSelectedContentElement::~HTMLSelectedContentElement() = default;

const bindings::WrapperTypeInfo*
HTMLSelectedContentElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLSelectedContentElement::kWrapperTypeInfo;
}

void HTMLSelectedContentElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(nearest_ancestor_select_);
}

void HTMLSelectedContentElement::CloneContentsFromOptionElement(
    const HTMLOptionElement* option) {
  if (disabled_) {
    return;
  }

  CHECK(!GetDocument().StatePreservingAtomicMoveInProgress());

  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  // Blink's VectorOf<Node>, which keeps the copies alive until they are in.
  NodeVector copies;
  if (option) {
    // The owner select may be null if the option was removed from its select
    // after the caller resolved it.
    HTMLSelectElement* const owner_select = option->OwnerSelectElement();
    CHECK(!owner_select || !owner_select->IsMultiple());
    for (Node* child = option->FirstChild(); child;
         child = child->NextSibling()) {
      copies.emplace_back(child->CloneNode(/*deep=*/true, exception_state));
    }
  }
  std::vector<bindings::NodeOrDOMString> nodes;
  nodes.reserve(copies.size());
  for (const cppgc::Persistent<Node>& copy : copies) {
    nodes.emplace_back(copy.Get());
  }

  // ReplaceChildren() only throws exceptions when encountering DOM hierarchy
  // errors, which shouldn't happen here.
  ReplaceChildren(nodes, exception_state);
  DCHECK(!exception_state.HadException());
}

Node::InsertionNotificationRequest HTMLSelectedContentElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);

  // We need to call SelectedContentElementInserted in InsertedInto instead of
  // DidNotifySubtreeInsertionsToDocument because
  // DidNotifySubtreeInsertionsToDocument calls other methods which iterate
  // through all descendant selectedcontent elements within the nearest
  // ancestor select element, which we optimize with a TreeOrderedList which
  // gets updated in SelectedContentElementInserted.
  //
  // The disabled state is also calculated here instead of the post-connection
  // steps to avoid having time in between insertion and post-insertion where
  // the element isn't considered disabled yet.

  disabled_ = false;
  HTMLSelectElement* first_ancestor_select = nullptr;
  for (Node* ancestor = ParentNode(); ancestor;
       ancestor = ancestor->ParentNode()) {
    if (!ancestor->IsElementNode()) {
      continue;
    }
    const auto* const element = static_cast<Element*>(ancestor);
    if (element->HasHTMLTagName(u"option") ||
        element->HasHTMLTagName(u"selectedcontent")) {
      // Putting a <selectedcontent> inside an <option> or another
      // <selectedcontent> can lead to infinite loops.
      disabled_ = true;
    }
    if (element->HasHTMLTagName(u"select")) {
      if (first_ancestor_select) {
        // If there are multiple ancestor selects, then cloning can lead to
        // infinite loops, so disable this element.
        disabled_ = true;
        break;
      }
      first_ancestor_select = static_cast<HTMLSelectElement*>(ancestor);
    }
  }

  if (nearest_ancestor_select_ != first_ancestor_select) {
    CHECK(!nearest_ancestor_select_);
    nearest_ancestor_select_ = first_ancestor_select;
    nearest_ancestor_select_->SelectedContentElementInserted(this);
  }

  return InsertionNotificationRequest::
      kInsertionShouldCallDidNotifySubtreeInsertions;
}

void HTMLSelectedContentElement::DidNotifySubtreeInsertionsToDocument() {
  // Clone from the nearest ancestor select element if this element isn't
  // disabled.
  // TODO(crbug.com/40236878): Use a flat tree traversal here.
  DCHECK_EQ(nearest_ancestor_select_.Get(), FirstAncestorSelect(*this));
  UpdateFromAncestorSelect();
}

void HTMLSelectedContentElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  HTMLSelectElement* const new_nearest_ancestor_select =
      FirstAncestorSelect(*this);
  if (new_nearest_ancestor_select == nearest_ancestor_select_) {
    return;
  }
  CHECK(nearest_ancestor_select_);
  CHECK(!new_nearest_ancestor_select);
  nearest_ancestor_select_->SelectedContentElementRemoved(this);
  nearest_ancestor_select_ = new_nearest_ancestor_select;
  disabled_ = false;
}

void HTMLSelectedContentElement::MovedFrom(Node& old_parent) {
  HTMLSelectElement::EnqueueAgentMicrotask(
      GetDocument(),
      base::BindOnce(
          [](cppgc::WeakPersistent<HTMLSelectedContentElement> self) {
            if (self) {
              self->UpdateFromAncestorSelect();
            }
          },
          cppgc::WeakPersistent<HTMLSelectedContentElement>(this)));
}

void HTMLSelectedContentElement::UpdateFromAncestorSelect() {
  if (!disabled_ && nearest_ancestor_select_) {
    nearest_ancestor_select_->UpdateIndividualSelectedcontent(*this);
  }
}

}  // namespace mitto
