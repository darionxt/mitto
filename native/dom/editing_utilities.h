// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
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
// What Blink's editing code asks of nodes.
//
// Whether a node is editable is a matter of its styles: contenteditable and
// design mode give an element a -webkit-user-modify that its descendants
// inherit, which pseudo_class_state.cc's IsEditableOrEditingHost() reads from
// the attributes alone instead. The styles are up to date first.
//
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.h

#ifndef MITTO_DOM_EDITING_UTILITIES_H_
#define MITTO_DOM_EDITING_UTILITIES_H_

#include "mitto/dom/editing_forward.h"

namespace mitto {

class Element;
class Node;

// Blink's IsEditable(): the nearest HTML element or document of `node`'s
// inclusive ancestors whose style says read-only or read-write decides; an
// inert one is read-only, and so is one with an inert attribute and no
// style. False for a pseudo-element, and in a document that no frame shows.
bool IsEditable(const Node& node);
// Blink's IsRootEditableElement(): an editable element whose parent is not,
// or the body: an editing host.
bool IsRootEditableElement(const Element& element);
// Blink's RootEditableElement(): the outermost element of the editable nodes
// from `node` up, which stops at the body, or null.
const Element* RootEditableElementOf(const Node& node);

// Blink's Node::CanContainRangeEndPoint(): whether a position may be in
// `node`. None may be in what shows something else than its content, as an
// image, a frame or a form control does.
bool CanContainRangeEndPoint(const Node& node);
// Whether editing passes over the content of `node`: no position may be in
// it, or it is an empty node that is not editable in one that is.
bool EditingIgnoresContent(const Node& node);
// Whether `node` is a table with a box.
bool IsDisplayInsideTable(const Node* node);

// Blink's AdjustForEditingBoundary() of a position that a hit test found. One
// whose container is not editable but whose anchor is goes to its offset in
// the container. It does not yet go to an editable position beside it, which
// the caret's moves of Blink's visible_units.h find.
PositionWithAffinity AdjustForEditingBoundary(
    const PositionWithAffinity& position_with_affinity);
PositionWithAffinity AdjustForEditingBoundary(const Position& position);

}  // namespace mitto

#endif  // MITTO_DOM_EDITING_UTILITIES_H_
