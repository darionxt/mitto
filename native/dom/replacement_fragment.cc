// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/replacement_fragment.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_fragments.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_iterator.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {
namespace {

// The DOM's own functions do what follows, as a script may see it: the nodes
// are in the page while it is tried what they show. What they throw goes
// nowhere.
void RemoveNode(Node& node) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  node.Remove(exception_state);
}

void AppendChild(Node& parent, Node& child) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  parent.AppendChild(&child, exception_state);
}

bool IsNodeRendered(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  return layout_object &&
         layout_object->Style().Visibility() == EVisibility::kVisible;
}

}  // namespace

ReplacementFragment::ReplacementFragment(Document& document,
                                         DocumentFragment& fragment,
                                         const VisibleSelection& selection)
    : document_(&document), fragment_(&fragment) {
  if (!fragment_->HasChildren()) {
    return;
  }

  Element* const editable_root =
      const_cast<Element*>(selection.RootEditableElement());
  DCHECK(editable_root);
  document_->UpdateStyleAndLayout();

  if (IsRichlyEditable(*editable_root)) {
    RemoveInterchangeNodes(*fragment_);
    return;
  }

  bool is_plain_text = true;
  for (const Node* node = fragment_->FirstChild(); node;
       node = node->NextSibling()) {
    if (IsInterchangeNewline(*node) && node == fragment_->LastChild()) {
      continue;
    }
    if (!node->IsTextNode()) {
      is_plain_text = false;
      break;
    }
  }
  // We don't need TestRendering for plain-text editing + plain-text insertion.
  if (is_plain_text) {
    RemoveInterchangeNodes(*fragment_);
    const std::u16string original_text = fragment_->DescendantTextContent();
    const std::u16string filtered_text =
        editable_root->FilterBeforeTextInserted(original_text);
    if (original_text != filtered_text) {
      fragment_ = CreateFragmentFromText(selection.ToNormalizedEphemeralRange(),
                                         filtered_text);
      RemoveInterchangeNodes(*fragment_);
    }
    UpdateTrivialReplacementText();
    const Element* const text_control = EnclosingTextControl(editable_root);
    if (text_control && IsHTMLElementNamed(*text_control, u"textarea")) {
      UpdateFragmentForTextArea();
    }
    return;
  }
  UpdateTrivialReplacementText();

  Element* holder = InsertFragmentForTestRendering(*editable_root);
  const std::u16string text = OriginalTextIgnoringVisibility(
      VisibleSelection(
          SelectionInDomTree{Position::FirstPositionInNode(*holder),
                             Position::LastPositionInNode(*holder)})
          .ToNormalizedEphemeralRange());

  RemoveInterchangeNodes(*holder);
  RemoveUnrenderedNodes(*holder);
  RestoreAndRemoveTestRenderingNodesToFragment(*holder);

  // Give the root a chance to change the text.
  const std::u16string filtered_text =
      editable_root->FilterBeforeTextInserted(text);
  document_->UpdateStyleAndLayout();
  fragment_ = CreateFragmentFromText(selection.ToNormalizedEphemeralRange(),
                                     filtered_text);

  // Fragment may have become trivial after recreation from text
  UpdateTrivialReplacementText();
  if (!fragment_->HasChildren()) {
    return;
  }

  holder = InsertFragmentForTestRendering(*editable_root);
  RemoveInterchangeNodes(*holder);
  RemoveUnrenderedNodes(*holder);
  RestoreAndRemoveTestRenderingNodesToFragment(*holder);
}

ReplacementFragment::~ReplacementFragment() = default;

Node* ReplacementFragment::FirstChild() const {
  return fragment_->FirstChild();
}

Node* ReplacementFragment::LastChild() const {
  return fragment_->LastChild();
}

NodeVector ReplacementFragment::TakeNodes() {
  NodeVector nodes;
  while (Node* const node = fragment_->FirstChild()) {
    nodes.emplace_back(node);
    fragment_->ParserRemoveChild(*node);
  }
  return nodes;
}

bool ReplacementFragment::IsEmpty() const {
  return !fragment_->HasChildren() && !has_interchange_newline_at_start_ &&
         !has_interchange_newline_at_end_;
}

bool ReplacementFragment::IsTrivialTextOnlyFragment() const {
  return FirstChild() && FirstChild() == LastChild() &&
         FirstChild()->IsTextNode();
}

bool ReplacementFragment::HasBlockLevelContent() const {
  for (const Node* node = fragment_->FirstChild(); node;
       node = node->NextInTree(fragment_)) {
    if (node->IsElementNode() &&
        IsProhibitedParagraphChild(static_cast<const Element&>(*node))) {
      return true;
    }
  }
  return false;
}

void ReplacementFragment::UpdateFragmentForTextArea() {
  DocumentFragment* const new_fragment = DocumentFragment::Create(*document_);
  std::vector<cppgc::Persistent<Node>> children;
  for (Node* node = fragment_->FirstChild(); node; node = node->NextSibling()) {
    children.emplace_back(node);
  }
  for (const cppgc::Persistent<Node>& node : children) {
    if (node->IsTextNode() &&
        static_cast<const Text&>(*node).Data().contains(u'\n')) {
      TextControlElement::AppendTextOrBr(static_cast<const Text&>(*node).Data(),
                                         *new_fragment);
    } else {
      AppendChild(*new_fragment, *node);
    }
  }
  fragment_ = new_fragment;
}

void ReplacementFragment::UpdateTrivialReplacementText() {
  if (IsTrivialTextOnlyFragment()) {
    trivial_text_ = static_cast<const Text*>(FirstChild())->Data();
  }
}

Element* ReplacementFragment::InsertFragmentForTestRendering(
    Element& root_editable_element) {
  Element* const holder = CreateDefaultParagraphElement(*document_);
  AppendChild(*holder, *fragment_);
  AppendChild(root_editable_element, *holder);
  document_->UpdateStyleAndLayout();
  return holder;
}

void ReplacementFragment::RemoveUnrenderedNodes(Element& holder) {
  std::vector<cppgc::Persistent<Node>> unrendered;
  for (Node* node = holder.FirstChild(); node;
       node = node->NextInTree(&holder)) {
    if (!IsNodeRendered(*node) && !IsTableStructureNode(*node)) {
      unrendered.emplace_back(node);
    }
  }
  for (const cppgc::Persistent<Node>& node : unrendered) {
    RemoveNode(*node);
  }
}

void ReplacementFragment::RestoreAndRemoveTestRenderingNodesToFragment(
    Element& holder) {
  while (Node* const node = holder.FirstChild()) {
    AppendChild(*fragment_, *node);
    if (node->ParentNode() == &holder) {
      break;
    }
  }
  RemoveNode(holder);
}

void ReplacementFragment::RemoveInterchangeNodes(Node& container) {
  has_interchange_newline_at_start_ = false;
  has_interchange_newline_at_end_ = false;

  // Interchange newlines at the "start" of the incoming fragment must be
  // either the first node in the fragment or the first leaf in the fragment.
  for (Node* node = container.FirstChild(); node; node = node->FirstChild()) {
    if (IsInterchangeNewline(*node)) {
      has_interchange_newline_at_start_ = true;
      RemoveNode(*node);
      break;
    }
  }
  // Interchange newlines at the "end" of the incoming fragment must be
  // either the last node in the fragment or the last leaf in the fragment.
  for (Node* node = container.LastChild(); node; node = node->LastChild()) {
    if (IsInterchangeNewline(*node)) {
      has_interchange_newline_at_end_ = true;
      RemoveNode(*node);
      break;
    }
  }
}

bool IsProhibitedParagraphChild(const Element& element) {
  // https://dvcs.w3.org/hg/editing/raw-file/57abe6d3cb60/editing.html#prohibited-paragraph-child
  static constexpr std::u16string_view kNames[] = {
      u"address",    u"article", u"aside",    u"blockquote", u"caption",
      u"center",     u"col",     u"colgroup", u"dd",         u"details",
      u"dir",        u"div",     u"dl",       u"dt",         u"fieldset",
      u"figcaption", u"figure",  u"footer",   u"form",       u"h1",
      u"h2",         u"h3",      u"h4",       u"h5",         u"h6",
      u"header",     u"hgroup",  u"hr",       u"li",         u"listing",
      u"main",       u"menu",    u"nav",      u"ol",         u"p",
      u"plaintext",  u"pre",     u"section",  u"summary",    u"table",
      u"tbody",      u"td",      u"tfoot",    u"th",         u"thead",
      u"tr",         u"ul",      u"xmp"};
  return std::ranges::contains(kNames, element.LocalName());
}

}  // namespace mitto
