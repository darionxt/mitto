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
//
// What an edit is about to insert in the place of a selection
// (replace_selection_command.h).
//
// Upstream: third_party/blink/renderer/core/editing/commands/replace_selection_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/editing_commands_utilities.cc

#ifndef MITTO_DOM_REPLACEMENT_FRAGMENT_H_
#define MITTO_DOM_REPLACEMENT_FRAGMENT_H_

#include <optional>
#include <string>

#include "base/memory/stack_allocated.h"
#include "mitto/dom/node.h"
#include "mitto/dom/visible_selection.h"

namespace mitto {

class Document;
class DocumentFragment;
class Element;

class ReplacementFragment {
  STACK_ALLOCATED();

 public:
  // Of `fragment`, whose nodes it takes, for `selection`, which is in an
  // editing host. Where only plain text goes, it has the text that they show
  // there, as the host or the text control lets it in.
  ReplacementFragment(Document& document,
                      DocumentFragment& fragment,
                      const VisibleSelection& selection);
  ReplacementFragment(const ReplacementFragment&) = delete;
  ReplacementFragment& operator=(const ReplacementFragment&) = delete;
  ~ReplacementFragment();

  Node* FirstChild() const;
  Node* LastChild() const;
  // Its nodes, which leave it.
  NodeVector TakeNodes();
  bool IsEmpty() const;
  bool IsTrivialTextOnlyFragment() const;
  // The one text that goes in where only plain text does, for the input event,
  // or null.
  const std::optional<std::u16string>& TrivialReplacementText() const {
    return trivial_text_;
  }
  // Whether it starts or ends with a line feed that parts it from what comes
  // before or after it.
  bool HasInterchangeNewlineAtStart() const {
    return has_interchange_newline_at_start_;
  }
  bool HasInterchangeNewlineAtEnd() const {
    return has_interchange_newline_at_end_;
  }
  // Whether it has an element that no paragraph may have in it.
  bool HasBlockLevelContent() const;

 private:
  void UpdateFragmentForTextArea();
  void UpdateTrivialReplacementText();
  // Puts the nodes into the page to see what they show there, and back.
  Element* InsertFragmentForTestRendering(Element& root_editable_element);
  void RemoveUnrenderedNodes(Element& holder);
  void RestoreAndRemoveTestRenderingNodesToFragment(Element& holder);
  void RemoveInterchangeNodes(Node& container);

  Document* document_;
  DocumentFragment* fragment_;
  std::optional<std::u16string> trivial_text_;
  bool has_interchange_newline_at_start_ = false;
  bool has_interchange_newline_at_end_ = false;
};

// Whether `element` is one that HTML lets no paragraph have in it.
bool IsProhibitedParagraphChild(const Element& element);

}  // namespace mitto

#endif  // MITTO_DOM_REPLACEMENT_FRAGMENT_H_
