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

#include "mitto/dom/reading_flow.h"

#include <algorithm>
#include <unordered_set>

#include "mitto/dom/element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace {

namespace traversal = layout_tree_builder_traversal;

const LayoutBox* GetLayoutBox(const Node& node) {
  const LayoutObject* const box = node.GetLayoutObject();
  return DynamicTo<LayoutBox>(box);
}

int ReadingOrderOf(const Element& element) {
  const ComputedStyle* const style = element.GetComputedStyle();
  return style ? style->ReadingOrder() : 0;
}

}  // namespace

bool IsReadingFlowContainer(const Node& node) {
  const LayoutBox* const box = GetLayoutBox(node);
  return box && box->IsReadingFlowContainer();
}

const Node* ReadingFlowContainerOrDisplayContents(const Node* node,
                                                  bool get_closest_ancestor) {
  if (!node) {
    return nullptr;
  }
  if (IsReadingFlowContainer(*node)) {
    return node;
  }
  if (node->IsElementNode() &&
      (get_closest_ancestor || traversal::HasDisplayContentsStyle(*node))) {
    const Node* const layout_parent = traversal::LayoutParent(*node);
    if (layout_parent && IsReadingFlowContainer(*layout_parent)) {
      return layout_parent;
    }
  }
  return nullptr;
}

std::vector<Element*> ReadingFlowChildren(const Element& element) {
  const bool is_non_container_slot =
      element.HasHTMLTagName(u"slot") && !IsReadingFlowContainer(element);
  const Node* const container =
      traversal::HasDisplayContentsStyle(element) || is_non_container_slot
          ? traversal::LayoutParent(element)
          : &element;
  CPPGC_PLUGIN_IGNORE("The flat tree holds them.")
  std::vector<Element*> children;
  if (!container || !IsReadingFlowContainer(*container)) {
    return children;
  }

  CPPGC_PLUGIN_IGNORE("The tree holds them, with their pseudo-elements.")
  std::unordered_set<const Node*> visited;
  const auto add = [&visited, &children](Node* child) {
    if (visited.insert(child).second && child->IsElementNode() &&
        child->GetPseudoId() == kPseudoIdNone) {
      children.push_back(static_cast<Element*>(child));
    }
  };
  // The items first. One may be in elements in `display: contents` within
  // `element`, of which the outermost is the child.
  for (const cppgc::Member<Node>& item :
       GetLayoutBox(*container)->ReadingFlowNodes()) {
    for (Node* node = item.Get(); node;) {
      // What a slot takes counts as a child of what is around the slot, but
      // for the slot itself, unless the slot is a container.
      const Node* anchor = node;
      if (!is_non_container_slot && node->GetPseudoId() == kPseudoIdNone) {
        if (const HTMLSlotElement* const slot =
                slot_assignment::FindSlot(*node);
            slot && !IsReadingFlowContainer(*slot)) {
          anchor = slot;
        }
      }
      Element* const parent = traversal::ParentElement(*anchor);
      if (parent == &element) {
        add(node);
        break;
      }
      node = parent;
    }
  }
  for (Node* const child : traversal::Children(element)) {
    add(child);
  }
  std::stable_sort(children.begin(), children.end(),
                   [](const Element* a, const Element* b) {
                     return ReadingOrderOf(*a) < ReadingOrderOf(*b);
                   });
  return children;
}

}  // namespace mitto
