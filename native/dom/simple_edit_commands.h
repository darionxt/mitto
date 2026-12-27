// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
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
// The changes of the tree that edits are made of, each of which can be undone.
// None changes what is not editable by the time it runs. What the DOM throws,
// they take, as Blink's do.
//
// Blink's commands that insert, delete and set text are one here, since all of
// them replace some of a node's data. It has more of these commands: for what
// edits of a style do.
//
// Upstream: third_party/blink/renderer/core/editing/commands/append_node_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/insert_node_before_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/insert_node_list_before_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/merge_identical_elements_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/remove_node_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/set_character_data_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/set_node_attribute_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/split_element_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/split_text_node_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/wrap_contents_in_dummy_span_command.h

#ifndef MITTO_DOM_SIMPLE_EDIT_COMMANDS_H_
#define MITTO_DOM_SIMPLE_EDIT_COMMANDS_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/dom/edit_command.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/node.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class Text;

// Puts `node`, which has no parent, after the children of `parent`.
class AppendNodeCommand final : public SimpleEditCommand {
 public:
  AppendNodeCommand(Node& parent, Node& node);
  ~AppendNodeCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;

 private:
  const cppgc::Member<Node> parent_;
  const cppgc::Member<Node> node_;
};

// Puts `insert_child`, which has no parent, before `ref_child`.
class InsertNodeBeforeCommand final : public SimpleEditCommand {
 public:
  InsertNodeBeforeCommand(Node& insert_child, Node& ref_child);
  ~InsertNodeBeforeCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;

 private:
  const cppgc::Member<Node> insert_child_;
  const cppgc::Member<Node> ref_child_;
};

// Puts `insert_children`, none of which has a parent, before `ref_child` in
// `parent`, or after its children for null. It asks once whether it may, where
// a command for each of them would.
class InsertNodeListBeforeCommand final : public SimpleEditCommand {
 public:
  InsertNodeListBeforeCommand(const NodeVector& insert_children,
                              Node& parent,
                              Node* ref_child);
  ~InsertNodeListBeforeCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;

 private:
  HeapVector<Node> insert_children_;
  const cppgc::Member<Node> parent_;
  const cppgc::Member<Node> ref_child_;
};

// Takes `node` out of its parent.
class RemoveNodeCommand final : public SimpleEditCommand {
 public:
  explicit RemoveNodeCommand(Node& node);
  ~RemoveNodeCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;

 private:
  const cppgc::Member<Node> node_;
  // Where it was, once it is out.
  cppgc::Member<Node> parent_;
  cppgc::Member<Node> ref_child_;
};

// Moves the children of `first` to the start of `second`, its next sibling,
// and takes it out.
class MergeIdenticalElementsCommand final : public SimpleEditCommand {
 public:
  MergeIdenticalElementsCommand(Element& first, Element& second);
  ~MergeIdenticalElementsCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;

 private:
  const cppgc::Member<Element> element1_;
  const cppgc::Member<Element> element2_;
  // The first child that `element2_` had, or null.
  cppgc::Member<Node> at_child_;
};

// Gives an attribute without a namespace of `element` the value `value`, or
// takes it away for null.
class SetNodeAttributeCommand final : public SimpleEditCommand {
 public:
  SetNodeAttributeCommand(Element& element,
                          const std::u16string& name,
                          const std::optional<std::u16string>& value);
  ~SetNodeAttributeCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;

 private:
  const cppgc::Member<Element> element_;
  const std::u16string name_;
  const std::optional<std::u16string> value_;
  std::optional<std::u16string> old_value_;
};

// Moves the children of `element` before `at_child` to a copy of it, which it
// puts before it and which keeps the id. Does nothing if there are none.
class SplitElementCommand final : public SimpleEditCommand {
 public:
  SplitElementCommand(Element& element, Node& at_child);
  ~SplitElementCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;
  void DoReapply() override;

 private:
  void ExecuteApply();

  cppgc::Member<Element> element1_;
  const cppgc::Member<Element> element2_;
  const cppgc::Member<Node> at_child_;
};

// Moves the children of `element` into a span, which becomes its only child.
class WrapContentsInDummySpanCommand final : public SimpleEditCommand {
 public:
  explicit WrapContentsInDummySpanCommand(Element& element);
  ~WrapContentsInDummySpanCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;
  void DoReapply() override;

 private:
  void ExecuteApply();

  const cppgc::Member<Element> element_;
  cppgc::Member<Element> dummy_span_;
};

// Moves the data of `text` before `offset`, which is inside it, to a new node
// before it. Callers count on `text` being the second one.
class SplitTextNodeCommand final : public SimpleEditCommand {
 public:
  SplitTextNodeCommand(Text& text, uint32_t offset);
  ~SplitTextNodeCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;
  void DoReapply() override;

 private:
  bool CanSplit() const;
  void InsertText1AndTrimText2();

  cppgc::Member<Text> text1_;
  const cppgc::Member<Text> text2_;
  const uint32_t offset_;
};

// Replaces `count` code units of `node`'s data from `offset` with `text`.
class ReplaceTextCommand final : public SimpleEditCommand {
 public:
  ReplaceTextCommand(Text& node,
                     uint32_t offset,
                     uint32_t count,
                     const std::u16string& text);
  ~ReplaceTextCommand() override;

  void Trace(cppgc::Visitor* visitor) const override;
  void DoApply(EditingState& editing_state) override;
  void DoUnapply() override;

 private:
  const cppgc::Member<Text> node_;
  const uint32_t offset_;
  const uint32_t count_;
  const std::u16string new_text_;
  std::u16string previous_text_for_undo_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SIMPLE_EDIT_COMMANDS_H_
