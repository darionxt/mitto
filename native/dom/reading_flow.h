// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All rights
// reserved.
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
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
// Copyright (C) 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nuanti Ltd.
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
// The order that `reading-flow` and `reading-order` give what a container
// holds, which sequential focus navigation and the segments of a focusgroup
// follow in place of the tree's order. Layout gives the order of a flexbox's
// items (LayoutBox::ReadingFlowNodes()).
//
// All of it reads the boxes as their last update and layout left them.
//
// Upstream: third_party/blink/renderer/core/dom/container_node.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/page/focus_controller.cc

#ifndef MITTO_DOM_READING_FLOW_H_
#define MITTO_DOM_READING_FLOW_H_

#include <vector>

namespace mitto {

class Element;
class Node;

// ContainerNode::IsReadingFlowContainer(): whether `reading-flow` orders the
// content of the node's box.
bool IsReadingFlowContainer(const Node& node);

// FocusController's: `node` if it is such a container, or, for an element in
// `display: contents`, the container that its content is laid out in, or else
// null. With `get_closest_ancestor`, that container for any element.
const Node* ReadingFlowContainerOrDisplayContents(
    const Node* node,
    bool get_closest_ancestor = false);

// Element::ReadingFlowChildren(): the children of `element` in the flat tree,
// in the order of the container that it is, or that its content is laid out in
// for an element in `display: contents` or a slot: the items in layout's order,
// each at the place of the first item in it, then what is no item, sorted by
// `reading-order`. Empty if there is no such container. Blink's has the texts
// and the pseudo-elements too, which its callers pass over. Only the tree holds
// them, so the list is good until the tree changes.
std::vector<Element*> ReadingFlowChildren(const Element& element);

}  // namespace mitto

#endif  // MITTO_DOM_READING_FLOW_H_
