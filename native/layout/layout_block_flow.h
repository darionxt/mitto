// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2003-2013 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A block container: the box of every element that lays its children out as
// blocks or in lines. Its children are either all inline-level or all
// block-level, beside the floats and the positioned boxes that go with either.
// As the first block-level child comes, each run of inline ones goes into an
// anonymous block, and as the last one goes, those blocks do too. In one that
// lays its content out in columns, inline children always have such a block,
// which takes part in the columns, as the container itself does not.
//
// Upstream: third_party/blink/renderer/core/layout/layout_block_flow.h
// Upstream: third_party/blink/renderer/core/layout/layout_block_flow.cc
// Upstream: third_party/blink/renderer/core/layout/layout_block_flow_hot.cc

#ifndef MITTO_LAYOUT_LAYOUT_BLOCK_FLOW_H_
#define MITTO_LAYOUT_LAYOUT_BLOCK_FLOW_H_

#include "mitto/layout/layout_block.h"

namespace mitto {

struct InlineNodeData;

class LayoutBlockFlow : public LayoutBlock {
 public:
  explicit LayoutBlockFlow(Node* node);

  static LayoutBlockFlow* CreateAnonymous(
      Document& document,
      scoped_refptr<const ComputedStyle> style);

  void Trace(cppgc::Visitor* visitor) const override;

  const char* GetName() const override;

  void AddChild(LayoutObject* new_child,
                LayoutObject* before_child = nullptr) override;
  void RemoveChild(LayoutObject* old_child) override;

  bool CreatesNewFormattingContext() const override;

  // Whether its first line is the first formatted line of an element, which
  // `text-indent` and `::first-line` apply to.
  bool CanContainFirstFormattedLine() const;

  // Whether the column properties can count for it, or for the content of a
  // fieldset.
  bool AllowsColumns() const;

  bool CanMergeWith(const LayoutBoxModelObject& other) const override;
  // Takes the children of an anonymous block in it over, and the block away.
  void CollapseAnonymousBlockChild(LayoutBlockFlow* child);

  // What the last layout collected from its inline children, or null before it
  // and where they are not inline.
  InlineNodeData* GetInlineNodeData() const { return inline_node_data_.Get(); }
  void SetInlineNodeData(InlineNodeData* data);

 protected:
  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

 private:
  void AddChildBeforeDescendant(LayoutObject* new_child,
                                LayoutObject* before_descendant);

  // Makes it a multicol container, or none any more, as its style asks.
  void UpdateForMulticol();

  // Puts every run of inline children into an anonymous block. A run ends at
  // `insertion_point`, where a block-level child is about to go in.
  void MakeChildrenNonInline(LayoutObject* insertion_point = nullptr);
  // Takes the anonymous blocks away where nothing else is in this one.
  void MakeChildrenInlineIfPossible();

  cppgc::Member<InlineNodeData> inline_node_data_;
};

template <>
struct DowncastTraits<LayoutBlockFlow> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsLayoutBlockFlow();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_LAYOUT_BLOCK_FLOW_H_
