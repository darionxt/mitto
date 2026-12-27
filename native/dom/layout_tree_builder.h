// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All rights
// reserved.
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2004-2011, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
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
// Copyright (C) 2015 Google Inc. All rights reserved.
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
// Gives nodes their boxes, and takes them away.
//
// A node gets its boxes after its parent has one, and in the order of the flat
// tree, so that each can tell from the box before it whether white space shows.
// The marks say where the tree has to change: SetNeedsReattachLayoutTree() on a
// node leaves a trail down from the root, which RebuildLayoutTree() follows.
// The style that a node's box gets is Element::BoxStyle(), and the flat tree is
// the one of NodeBoxState. BoxTree keeps both, and leads the rest.
//
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder.h
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder.cc
// Upstream: third_party/blink/renderer/core/dom/container_node.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/node.h
// Upstream: third_party/blink/renderer/core/dom/text.cc
// Upstream: third_party/blink/renderer/core/html/html_slot_element.cc

#ifndef MITTO_DOM_LAYOUT_TREE_BUILDER_H_
#define MITTO_DOM_LAYOUT_TREE_BUILDER_H_

#include "v8/include/cppgc/macros.h"

namespace mitto {

class Element;
class LayoutObject;
class Node;
class Text;
class WhitespaceAttacher;

// What a node learns of its surroundings as it gets its box.
struct AttachContext {
  CPPGC_STACK_ALLOCATED();

 public:
  // The box that a new one goes into, or null where none may be made.
  LayoutObject* parent = nullptr;
  // LayoutObject of the previous in-flow sibling. We use this to know whether
  // we need to create a LayoutText for a whitespace text node.
  LayoutObject* previous_in_flow = nullptr;
  // The next sibling, once something has asked for it.
  LayoutObject* next_sibling = nullptr;
  bool next_sibling_valid = false;
  // Whether `previous_in_flow` is known. Else a text of white space alone gets
  // no box until the box before it is.
  bool use_previous_in_flow = false;
};

// Marks `node`, which is in the tree, and the way down to it.
void SetNeedsReattachLayoutTree(Node& node);
// Marks only the way down to it.
void MarkAncestorsWithChildNeedsReattachLayoutTree(Node& node);

// Makes the boxes of `node` and of all that is in it.
void AttachLayoutTree(Node& node, AttachContext& context);
// Makes the boxes of all that is in `element` anew, and clears its marks. Its
// own box stays, as it is being laid out.
void ReattachLayoutTreeChildren(Element& element);
// What becomes of what layout told the elements that lose their boxes: the
// sizes of containers, and the fallbacks of position-try that fit.
enum class DetachKind {
  // They forget both, and the mouse is over them no more.
  kForGood,
  // For another place in the flat tree, or in the same as it was: they forget
  // both, and the mouse may still be over them.
  kForNewPlace,
  // For a style that gives no box: they forget the sizes, while the fallbacks
  // count until the next rendering opportunity.
  kReattach,
  // As kReattach, for an element whose own animation makes its style one that
  // gives no box. The animation goes on, while those inside the element end.
  kKeepAnimations,
  // For hidden content, which keeps its boxes in Blink: they keep both, and
  // the animations go on. What is in the top layer is as for kReattach.
  kHidden,
};

// Takes `node` out of the tree for good, with all that is in it: its boxes, its
// marks, its style, its CSS animations and its place in the flat tree. Nothing
// but the end of its hover happens if the node is not in there.
void DetachLayoutTree(Node& node, DetachKind kind = DetachKind::kForGood);
// Gives `text` its box, or takes it away, where that is not as `context` has
// it.
void ReattachLayoutTreeIfNeeded(Text& text, AttachContext& context);
// Gives the box of `text` its new data, or marks the text where those need
// another box or none.
void UpdateTextLayoutObject(Text& text);

// Whether RebuildLayoutTree() has anything to do in `element`.
bool NeedsRebuildLayoutTree(const Element& element,
                            const WhitespaceAttacher& whitespace_attacher);
// Follows the marks from `element` down and clears them.
void RebuildLayoutTree(Element& element,
                       WhitespaceAttacher& whitespace_attacher);

bool ContainsOnlyWhitespaceOrEmpty(const Text& text);

}  // namespace mitto

#endif  // MITTO_DOM_LAYOUT_TREE_BUILDER_H_
