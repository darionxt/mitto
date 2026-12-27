// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2005, 2008 Apple Inc. All rights reserved.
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
// Copyright 2017 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/append_node_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/insert_node_before_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/insert_node_list_before_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/merge_identical_elements_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/remove_node_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/set_character_data_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/set_node_attribute_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/split_element_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/split_text_node_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/wrap_contents_in_dummy_span_command.cc

#include "mitto/dom/simple_edit_commands.h"

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/function_ref.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/node.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace {

// Whether the DOM did `operation`. What it throws goes nowhere.
bool Succeeds(base::FunctionRef<void(bindings::ExceptionState& exception_state)>
                  operation) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  operation(exception_state);
  return !exception_state.HadException();
}

// Puts `child` before `next`, or after the children of `parent` for null.
bool Insert(Node& parent, Node& child, Node* next) {
  return Succeeds([&](bindings::ExceptionState& exception_state) {
    parent.InsertBefore(&child, next, exception_state);
  });
}

void Remove(Node& node) {
  Succeeds([&](bindings::ExceptionState& exception_state) {
    node.Remove(exception_state);
  });
}

bool Replace(Text& node,
             uint32_t offset,
             uint32_t count,
             const std::u16string& text) {
  return Succeeds([&](bindings::ExceptionState& exception_state) {
    node.ReplaceData(offset, count, text, exception_state);
  });
}

// The children of `parent` before `end`, or all of them for null.
NodeVector ChildrenBefore(const Node& parent, const Node* end) {
  NodeVector children;
  for (Node* child = parent.FirstChild(); child && child != end;
       child = child->NextSibling()) {
    children.emplace_back(child);
  }
  return children;
}

// Each of `children` goes, in their order, before `next` in `parent`.
void MoveInto(Node& parent, const NodeVector& children, Node* next) {
  for (const cppgc::Persistent<Node>& child : children) {
    Insert(parent, *child, next);
  }
}

void SetAttribute(Element& element,
                  const std::u16string& name,
                  const std::optional<std::u16string>& value) {
  if (value) {
    element.SetAttributeWithoutValidation(name, *value);
  } else {
    element.RemoveAttribute(name);
  }
}

}  // namespace

AppendNodeCommand::AppendNodeCommand(Node& parent, Node& node)
    : SimpleEditCommand(parent.GetDocument()), parent_(&parent), node_(&node) {
  DCHECK(!node_->ParentNode());
  DCHECK(CanEditChildrenOf(*parent_));
}

AppendNodeCommand::~AppendNodeCommand() = default;

void AppendNodeCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(parent_);
  visitor->Trace(node_);
  SimpleEditCommand::Trace(visitor);
}

void AppendNodeCommand::DoApply(EditingState& editing_state) {
  if (!CanEditChildrenOf(*parent_)) {
    return;
  }
  Insert(*parent_, *node_, nullptr);
}

void AppendNodeCommand::DoUnapply() {
  if (!IsEditable(*parent_)) {
    return;
  }
  Remove(*node_);
}

InsertNodeBeforeCommand::InsertNodeBeforeCommand(Node& insert_child,
                                                 Node& ref_child)
    : SimpleEditCommand(ref_child.GetDocument()),
      insert_child_(&insert_child),
      ref_child_(&ref_child) {
  DCHECK(!insert_child_->ParentNode());
  DCHECK(ref_child_->ParentNode());
  DCHECK(CanEditChildrenOf(*ref_child_->ParentNode()));
}

InsertNodeBeforeCommand::~InsertNodeBeforeCommand() = default;

void InsertNodeBeforeCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(insert_child_);
  visitor->Trace(ref_child_);
  SimpleEditCommand::Trace(visitor);
}

void InsertNodeBeforeCommand::DoApply(EditingState& editing_state) {
  GetDocument().UpdateStyleAndLayoutTree();
  Node* const parent = ref_child_->ParentNode();
  if (!parent || !IsEditable(*parent)) {
    return;
  }
  if (!Insert(*parent, *insert_child_, ref_child_.Get())) {
    editing_state.Abort();
  }
}

void InsertNodeBeforeCommand::DoUnapply() {
  GetDocument().UpdateStyleAndLayoutTree();
  const Node* const parent = ref_child_->ParentNode();
  if (!parent || !IsEditable(*parent)) {
    return;
  }
  Remove(*insert_child_);
}

InsertNodeListBeforeCommand::InsertNodeListBeforeCommand(
    const NodeVector& insert_children,
    Node& parent,
    Node* ref_child)
    : SimpleEditCommand(parent.GetDocument()),
      parent_(&parent),
      ref_child_(ref_child) {
  DCHECK(CanEditChildrenOf(*parent_));
  for (const cppgc::Persistent<Node>& child : insert_children) {
    DCHECK(!child->ParentNode());
    insert_children_.push_back(child.Get());
  }
}

InsertNodeListBeforeCommand::~InsertNodeListBeforeCommand() = default;

void InsertNodeListBeforeCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(insert_children_);
  visitor->Trace(parent_);
  visitor->Trace(ref_child_);
  SimpleEditCommand::Trace(visitor);
}

void InsertNodeListBeforeCommand::DoApply(EditingState& editing_state) {
  GetDocument().UpdateStyleAndLayoutTree();
  if (!IsEditable(*parent_)) {
    return;
  }
  for (size_t i = 0; i < insert_children_.size(); ++i) {
    Node& child = *insert_children_[i];
    if (!Insert(*parent_, child, ref_child_.Get()) ||
        child.ParentNode() != parent_) {
      editing_state.Abort();
      return;
    }
  }
}

void InsertNodeListBeforeCommand::DoUnapply() {
  GetDocument().UpdateStyleAndLayoutTree();
  if (!IsEditable(*parent_)) {
    return;
  }
  for (size_t i = 0; i < insert_children_.size(); ++i) {
    Remove(*insert_children_[i]);
  }
}

RemoveNodeCommand::RemoveNodeCommand(Node& node)
    : SimpleEditCommand(node.GetDocument()), node_(&node) {
  DCHECK(node_->ParentNode());
}

RemoveNodeCommand::~RemoveNodeCommand() = default;

void RemoveNodeCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node_);
  visitor->Trace(parent_);
  visitor->Trace(ref_child_);
  SimpleEditCommand::Trace(visitor);
}

void RemoveNodeCommand::DoApply(EditingState& editing_state) {
  Node* const parent = node_->ParentNode();
  if (!parent) {
    return;
  }
  GetDocument().UpdateStyleAndLayoutTree();
  if (!CanEditChildrenOf(*parent)) {
    return;
  }

  parent_ = parent;
  Node* const next = node_->NextSibling();
  ref_child_ =
      TextControlElement::IsPlaceholderBreakElement(next) ? nullptr : next;
  Remove(*node_);
  // Removing a node can fire events at once, such as the unload events of an
  // iframe, whose listeners may break the document.
  const Document& document = node_->GetDocument();
  if (!document.GetFrame() || !document.DocumentElement()) {
    editing_state.Abort();
  }
}

void RemoveNodeCommand::DoUnapply() {
  Node* const parent = parent_.Get();
  Node* const ref_child = ref_child_.Get();
  parent_ = nullptr;
  ref_child_ = nullptr;
  if (!parent || !IsEditable(*parent)) {
    return;
  }
  if (Node* const last_child = parent->LastChild();
      !ref_child && TextControlElement::IsPlaceholderBreakElement(last_child)) {
    Remove(*last_child);
  }
  Insert(*parent, *node_, ref_child);
}

MergeIdenticalElementsCommand::MergeIdenticalElementsCommand(Element& first,
                                                             Element& second)
    : SimpleEditCommand(first.GetDocument()),
      element1_(&first),
      element2_(&second) {
  DCHECK_EQ(element1_->NextSibling(), element2_.Get());
}

MergeIdenticalElementsCommand::~MergeIdenticalElementsCommand() = default;

void MergeIdenticalElementsCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element1_);
  visitor->Trace(element2_);
  visitor->Trace(at_child_);
  SimpleEditCommand::Trace(visitor);
}

void MergeIdenticalElementsCommand::DoApply(EditingState& editing_state) {
  if (element1_->NextSibling() != element2_.Get() || !IsEditable(*element1_) ||
      !IsEditable(*element2_)) {
    return;
  }
  at_child_ = element2_->FirstChild();
  MoveInto(*element2_, ChildrenBefore(*element1_, nullptr), at_child_.Get());
  Remove(*element1_);
}

void MergeIdenticalElementsCommand::DoUnapply() {
  const Node* const at_child = at_child_.Get();
  at_child_ = nullptr;
  Node* const parent = element2_->ParentNode();
  if (!parent || !IsEditable(*parent) ||
      !Insert(*parent, *element1_, element2_.Get())) {
    return;
  }
  MoveInto(*element1_, ChildrenBefore(*element2_, at_child), nullptr);
}

SetNodeAttributeCommand::SetNodeAttributeCommand(
    Element& element,
    const std::u16string& name,
    const std::optional<std::u16string>& value)
    : SimpleEditCommand(element.GetDocument()),
      element_(&element),
      name_(name),
      value_(value) {}

SetNodeAttributeCommand::~SetNodeAttributeCommand() = default;

void SetNodeAttributeCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  SimpleEditCommand::Trace(visitor);
}

void SetNodeAttributeCommand::DoApply(EditingState& editing_state) {
  old_value_ = element_->GetAttribute(name_);
  SetAttribute(*element_, name_, value_);
}

void SetNodeAttributeCommand::DoUnapply() {
  SetAttribute(*element_, name_, old_value_);
  old_value_.reset();
}

SplitElementCommand::SplitElementCommand(Element& element, Node& at_child)
    : SimpleEditCommand(element.GetDocument()),
      element2_(&element),
      at_child_(&at_child) {
  DCHECK_EQ(at_child_->ParentNode(), element2_.Get());
}

SplitElementCommand::~SplitElementCommand() = default;

void SplitElementCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element1_);
  visitor->Trace(element2_);
  visitor->Trace(at_child_);
  SimpleEditCommand::Trace(visitor);
}

void SplitElementCommand::DoApply(EditingState& editing_state) {
  element1_ = &element2_->CloneWithoutChildren();
  ExecuteApply();
}

void SplitElementCommand::DoUnapply() {
  if (!element1_ || !IsEditable(*element1_) || !IsEditable(*element2_)) {
    return;
  }
  MoveInto(*element2_, ChildrenBefore(*element1_, nullptr),
           element2_->FirstChild());
  // The attribute's change tells the observers of the ID, so it takes a copy.
  if (const std::optional<std::u16string> id = element1_->GetAttribute(u"id")) {
    element2_->SetAttributeWithoutValidation(u"id", *id);
  }
  Remove(*element1_);
}

void SplitElementCommand::DoReapply() {
  if (element1_) {
    ExecuteApply();
  }
}

void SplitElementCommand::ExecuteApply() {
  if (at_child_->ParentNode() != element2_.Get()) {
    return;
  }
  const NodeVector children = ChildrenBefore(*element2_, at_child_.Get());
  Node* const parent = element2_->ParentNode();
  if (!parent || !IsEditable(*parent) || children.empty() ||
      !Insert(*parent, *element1_, element2_.Get())) {
    return;
  }
  // The same ID can't be for more than one element.
  element2_->RemoveAttribute(u"id");
  MoveInto(*element1_, children, nullptr);
}

WrapContentsInDummySpanCommand::WrapContentsInDummySpanCommand(Element& element)
    : SimpleEditCommand(element.GetDocument()), element_(&element) {}

WrapContentsInDummySpanCommand::~WrapContentsInDummySpanCommand() = default;

void WrapContentsInDummySpanCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  visitor->Trace(dummy_span_);
  SimpleEditCommand::Trace(visitor);
}

void WrapContentsInDummySpanCommand::DoApply(EditingState& editing_state) {
  dummy_span_ = CreateHTMLElement(GetDocument(), u"span");
  ExecuteApply();
}

void WrapContentsInDummySpanCommand::DoUnapply() {
  if (!dummy_span_ || !IsEditable(*element_)) {
    return;
  }
  MoveInto(*element_, ChildrenBefore(*dummy_span_, nullptr), nullptr);
  Remove(*dummy_span_);
}

void WrapContentsInDummySpanCommand::DoReapply() {
  if (!dummy_span_ || !IsEditable(*element_)) {
    return;
  }
  ExecuteApply();
}

void WrapContentsInDummySpanCommand::ExecuteApply() {
  MoveInto(*dummy_span_, ChildrenBefore(*element_, nullptr), nullptr);
  Insert(*element_, *dummy_span_, nullptr);
}

SplitTextNodeCommand::SplitTextNodeCommand(Text& text, uint32_t offset)
    : SimpleEditCommand(text.GetDocument()), text2_(&text), offset_(offset) {
  DCHECK_GT(offset_, 0u);
  DCHECK_LT(offset_, text2_->Length());
}

SplitTextNodeCommand::~SplitTextNodeCommand() = default;

void SplitTextNodeCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(text1_);
  visitor->Trace(text2_);
  SimpleEditCommand::Trace(visitor);
}

void SplitTextNodeCommand::DoApply(EditingState& editing_state) {
  if (!CanSplit()) {
    return;
  }
  const std::u16string prefix_text = text2_->Data().substr(0, offset_);
  if (prefix_text.empty()) {
    return;
  }
  text1_ = Text::Create(GetDocument(), prefix_text);
  InsertText1AndTrimText2();
}

void SplitTextNodeCommand::DoUnapply() {
  if (!text1_ || !IsEditable(*text1_)) {
    return;
  }
  Replace(*text2_, 0, 0, text1_->Data());
  GetDocument().UpdateStyleAndLayout();
  Remove(*text1_);
}

void SplitTextNodeCommand::DoReapply() {
  if (text1_ && CanSplit()) {
    InsertText1AndTrimText2();
  }
}

bool SplitTextNodeCommand::CanSplit() const {
  const Node* const parent = text2_->ParentNode();
  return parent && IsEditable(*parent);
}

void SplitTextNodeCommand::InsertText1AndTrimText2() {
  if (!Insert(*text2_->ParentNode(), *text1_, text2_.Get())) {
    return;
  }
  Replace(*text2_, 0, offset_, std::u16string());
  GetDocument().UpdateStyleAndLayout();
}

ReplaceTextCommand::ReplaceTextCommand(Text& node,
                                       uint32_t offset,
                                       uint32_t count,
                                       const std::u16string& text)
    : SimpleEditCommand(node.GetDocument()),
      node_(&node),
      offset_(offset),
      count_(count),
      new_text_(text) {
  DCHECK_LE(offset_, node_->Length());
  DCHECK_LE(count_, node_->Length() - offset_);
}

ReplaceTextCommand::~ReplaceTextCommand() = default;

void ReplaceTextCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node_);
  SimpleEditCommand::Trace(visitor);
}

void ReplaceTextCommand::DoApply(EditingState& editing_state) {
  GetDocument().UpdateStyleAndLayoutTree();
  // A script may have made the data shorter since it was first replaced.
  if (!IsEditable(*node_) || offset_ > node_->Length()) {
    return;
  }
  previous_text_for_undo_ = node_->Data().substr(offset_, count_);
  Replace(*node_, offset_, count_, new_text_);
}

void ReplaceTextCommand::DoUnapply() {
  GetDocument().UpdateStyleAndLayoutTree();
  if (!IsEditable(*node_)) {
    return;
  }
  Replace(*node_, offset_, static_cast<uint32_t>(new_text_.size()),
          previous_text_for_undo_);
}

}  // namespace mitto
