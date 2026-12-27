// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2011 Igalia S.L.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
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
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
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
// Copyright (C) 2010 Google, Inc. All Rights Reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
// Copyright (C) 2011, 2014 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY GOOGLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL GOOGLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/paragraph_copy.h"

#include <stdint.h>

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/scripting_attributes.h"
#include "mitto/dom/text.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {
namespace {

bool IsOneOf(const Node& node,
             std::initializer_list<std::u16string_view> names) {
  return std::ranges::any_of(names, [&](std::u16string_view name) {
    return IsHTMLElementNamed(node, name);
  });
}

bool IsPresentationalHtmlElement(const Node& node) {
  return IsOneOf(node, {u"u", u"s", u"strike", u"i", u"em", u"b", u"strong"});
}

bool IsTablePartElement(const Node& node) {
  return IsOneOf(node, {u"td", u"th", u"caption", u"col", u"colgroup", u"thead",
                        u"tbody", u"tfoot", u"tr"});
}

Element* EnclosingElementNamed(Node* node, std::u16string_view name) {
  while (node && !IsHTMLElementNamed(*node, name)) {
    node = node->ParentNode();
  }
  return static_cast<Element*>(node);
}

bool ContainsOnlyBRElement(const Node& node) {
  const Node* const first_child = node.FirstChild();
  return first_child && first_child == node.LastChild() &&
         IsHTMLElementNamed(*first_child, u"br");
}

// ShouldSerializeUnrenderedElement().
bool IsCopiedUnrendered(Node& node) {
  if (node.IsElementNode()) {
    const ComputedStyle* const style =
        static_cast<const Element&>(node).GetComputedStyle();
    if (style && style->Display() == EDisplay::kContents) {
      return true;
    }
  }
  return EnclosingElementNamed(&node, u"select");
}

bool IsPlugin(const Element& element) {
  return IsOneOf(element, {u"applet", u"object"});
}

// Leaves the children of `element` in its place.
void ReplaceWithChildren(Element& element) {
  Node& parent = *element.ParentNode();
  while (Node* const child = element.FirstChild()) {
    element.ParserRemoveChild(*child);
    parent.ParserInsertBefore(child, element);
  }
  parent.ParserRemoveChild(element);
}

// The parser makes one text of those that come together in an element. Those
// directly in the fragment stay apart: Blink's markup has each in a span with
// the paragraph's style, which goes again where the copy goes in.
void JoinTexts(DocumentFragment& root) {
  for (Node* node = root.FirstChild(); node;
       node = NodeTraversal::Next(*node, &root)) {
    if (!node->IsTextNode() || node->ParentNode() == &root) {
      continue;
    }
    Text& text = static_cast<Text&>(*node);
    while (text.NextSibling() && text.NextSibling()->IsTextNode()) {
      Text& next = static_cast<Text&>(*text.NextSibling());
      text.ParserAppendData(next.Data());
      text.ParentNode()->ParserRemoveChild(next);
    }
  }
}

// What a parser that disallows scripting and plugins leaves out: a script with
// its text, and the tags of a plugin.
void RemoveScripting(DocumentFragment& root) {
  for (Node* node = root.FirstChild(); node;) {
    if (!node->IsElementNode()) {
      node = NodeTraversal::Next(*node, &root);
      continue;
    }
    Element& element = static_cast<Element&>(*node);
    if (element.LocalName() == u"script" ||
        IsHTMLElementNamed(element, u"embed")) {
      node = NodeTraversal::NextSkippingChildren(*node, &root);
      element.ParentNode()->ParserRemoveChild(element);
      continue;
    }
    node = NodeTraversal::Next(*node, &root);
    if (IsPlugin(element) && element.ParentNode() != &root) {
      ReplaceWithChildren(element);
      continue;
    }
    // A copy, since what is removed goes from the element's own.
    const std::vector<Element::Attribute> attributes = element.attributes();
    for (const Element::Attribute& attribute : attributes) {
      if (IsScriptingAttribute(element, attribute)) {
        element.RemoveAttribute(attribute.name);
      }
    }
  }
  JoinTexts(root);
  for (Node* node = root.FirstChild(); node;) {
    Node& child = *node;
    node = node->NextSibling();
    if (child.IsElementNode() && IsPlugin(static_cast<Element&>(child))) {
      ReplaceWithChildren(static_cast<Element&>(child));
    }
  }
}

// What the parser makes of the tag of `element`: unlike a clone, it has nothing
// that a user or a script did to the element, such as a checkbox's state.
Element& CopyFromAttributes(const Element& element) {
  Element& copy = *element.GetDocument().CreateElement(
      element.NamespaceURI(), element.Prefix(), element.LocalName(),
      element.IsValue());
  // An input's type waits for its attributes, unless a constructor has already
  // given it some.
  HTMLInputElement* const input =
      copy.HasHTMLTagName(u"input") && !copy.HasAttributes()
          ? static_cast<HTMLInputElement*>(&copy)
          : nullptr;
  if (input) {
    input->SetCreatedByParser();
  }
  for (const Element::Attribute& attribute : element.attributes()) {
    copy.SetAttributeWithoutValidation(attribute.name, attribute.value);
  }
  if (input) {
    input->ParserDidSetAttributes();
  }
  return copy;
}

// A copy of `element`, which goes around what is copied, with nothing in it. A
// block does not begin another paragraph in the one that it goes to.
Element& InlineCopy(const Element& element) {
  Element& copy = CopyFromAttributes(element);
  if (element.IsHTMLElement() && IsEnclosingBlock(element)) {
    std::u16string style = copy.GetAttribute(u"style").value_or(u"");
    if (!style.empty()) {
      style += u"; ";
    }
    copy.SetInlineStyleProperties(style + u"display: inline !important");
  }
  return copy;
}

// StyledMarkupTraverser and StyledMarkupAccumulator, whose markup is a tree
// here.
class ParagraphCopier {
  CPPGC_STACK_ALLOCATED();

 public:
  ParagraphCopier(const Position& start, const Position& end)
      : start_(start),
        end_(end),
        fragment_(*DocumentFragment::Create(*start.GetDocument())),
        open_(&fragment_) {}
  ParagraphCopier(const ParagraphCopier&) = delete;
  ParagraphCopier& operator=(const ParagraphCopier&) = delete;

  // Copies the nodes from `start_node` to the one before `past_end`, and gives
  // the last one whose end the copy has.
  Node* Traverse(Node* start_node, Node* past_end);
  // Puts a copy of `node` around all that there is, if it is an element.
  void Wrap(const Node& node);

  DocumentFragment& Fragment() { return fragment_; }

 private:
  void Open(const Node& node);
  void Close(const Node& node);

  const Position start_;
  const Position end_;
  DocumentFragment& fragment_;
  // The copy that is still open, or the fragment.
  Node* open_;
};

void ParagraphCopier::Open(const Node& node) {
  if (node.IsElementNode()) {
    Element& copy = CopyFromAttributes(static_cast<const Element&>(node));
    open_->ParserAppendChild(&copy);
    open_ = &copy;
    return;
  }
  if (!node.IsTextNode()) {
    open_->ParserAppendChild(node.Clone(node.GetDocument(), /*deep=*/false));
    return;
  }
  const Text& text = static_cast<const Text&>(node);
  uint32_t from = 0;
  uint32_t to = text.Length();
  if (end_.ComputeContainerNode() == &text) {
    to = std::min(to, end_.ComputeOffsetInContainerNode());
  }
  if (start_.ComputeContainerNode() == &text) {
    from = std::min(to, start_.ComputeOffsetInContainerNode());
  }
  if (from < to) {
    open_->ParserAppendChild(
        Text::Create(text.GetDocument(), text.Data().substr(from, to - from)));
  }
}

void ParagraphCopier::Close(const Node& node) {
  if (node.IsElementNode()) {
    DCHECK(open_ != &fragment_);
    open_ = open_->ParentNode();
  }
}

void ParagraphCopier::Wrap(const Node& node) {
  DCHECK(open_ == &fragment_);
  if (!node.IsElementNode()) {
    return;
  }
  Element& copy = InlineCopy(static_cast<const Element&>(node));
  while (Node* const child = fragment_.FirstChild()) {
    fragment_.ParserRemoveChild(*child);
    copy.ParserAppendChild(child);
  }
  fragment_.ParserAppendChild(&copy);
}

Node* ParagraphCopier::Traverse(Node* start_node, Node* past_end) {
  NodeVector ancestors_to_close;
  Node* next = nullptr;
  Node* last_closed = nullptr;
  for (Node* node = start_node; node && node != past_end; node = next) {
    next = NodeTraversal::Next(*node);
    if (IsEnclosingBlock(*node) && CanHaveChildrenForEditing(*node) &&
        next == past_end && !ContainsOnlyBRElement(*node) &&
        !IsTablePartElement(*node)) {
      // Don't write out empty block containers that aren't fully selected
      // unless the block container only contains br element or is a part of
      // table.
      continue;
    }

    if (node->GetLayoutObject() || IsCopiedUnrendered(*node)) {
      // Add the node to the copy if we're not skipping the descendants.
      Open(*node);
      // If node has no children, close it now.
      if (node->FirstChild()) {
        if (next == past_end && ContainsOnlyBRElement(*node)) {
          // node is not fully selected and node contains only one br element
          // as child. Close the br now.
          Open(*next);
          Close(*next);
          last_closed = next;
        } else {
          ancestors_to_close.emplace_back(node);
        }
        continue;
      }
      Close(*node);
      last_closed = node;
    } else {
      next = NodeTraversal::NextSkippingChildren(*node);
      // Don't skip over the end.
      if (past_end && NodeTraversal::IsDescendantOf(*past_end, *node)) {
        next = past_end;
      }
    }

    // If we didn't open a node and there's no more siblings or we're at the
    // end of the traversal, take care of ancestors.
    if (node->NextSibling() && next != past_end) {
      continue;
    }

    // Close up the ancestors.
    while (!ancestors_to_close.empty()) {
      Node& ancestor = *ancestors_to_close.back();
      if (next && next != past_end &&
          NodeTraversal::IsDescendantOf(*next, ancestor)) {
        break;
      }
      // Not at the end of the range, close ancestors up to sibling of next
      // node.
      Close(ancestor);
      last_closed = &ancestor;
      ancestors_to_close.pop_back();
    }

    // Surround what there is with the ancestors we never opened as we leave the
    // subtree(s) rooted at those ancestors.
    const Node* const next_parent = next ? next->ParentNode() : nullptr;
    if (next == past_end || node == next_parent) {
      continue;
    }
    const Node& last_ancestor_closed_or_self =
        last_closed && NodeTraversal::IsDescendantOf(*node, *last_closed)
            ? *last_closed
            : *node;
    for (Node* parent = last_ancestor_closed_or_self.ParentNode();
         parent && parent != next_parent; parent = parent->ParentNode()) {
      // All ancestors that aren't among the ones to close should either be
      // unrendered or ones that we never encountered during a pre-order
      // traversal starting at the start.
      if (!parent->GetLayoutObject()) {
        continue;
      }
      Wrap(*parent);
      last_closed = parent;
    }
  }

  // If traversal stopped exactly at the end, any ancestors that were opened
  // and never revisited remain. Close them.
  while (!ancestors_to_close.empty()) {
    last_closed = ancestors_to_close.back().Get();
    Close(*last_closed);
    ancestors_to_close.pop_back();
  }
  return last_closed;
}

// HighestAncestorToWrapMarkup(): the outermost of the elements around the
// paragraph that go with it, or null.
Element* HighestAncestorToWrap(const Position& start, const Position& end) {
  Node* const common_ancestor = NodeTraversal::CommonAncestor(
      *start.ComputeContainerNode(), *end.ComputeContainerNode());
  Element* special_common_ancestor = nullptr;
  if (common_ancestor->GetLayoutObject()) {
    // We want to constrain the ancestor to the enclosing block.
    // Ex: <b><p></p></b> is an ill-formed html and we don't want to return <b>
    // as the ancestor because paragraph element is the enclosing block of the
    // start and end positions.
    const Node* const constraining_ancestor =
        EnclosingBlock(Position::FirstPositionInOrBeforeNode(*common_ancestor));
    for (Node* node = common_ancestor; node && node != constraining_ancestor;
         node = node->ParentNode()) {
      if (IsPresentationalHtmlElement(*node)) {
        special_common_ancestor = static_cast<Element*>(node);
      }
    }
  }

  // If a single tab is selected, the common ancestor will be a text node inside
  // a tab span. If two or more tabs are selected, it will be the tab span.
  if (!special_common_ancestor) {
    Node* const node = common_ancestor->IsTextNode()
                           ? common_ancestor->ParentNode()
                           : common_ancestor;
    if (node && IsTabSpanElement(*node)) {
      special_common_ancestor = static_cast<Element*>(node);
    }
  }

  Element* const enclosing_anchor = EnclosingElementNamed(
      special_common_ancestor ? special_common_ancestor : common_ancestor,
      u"a");
  return enclosing_anchor ? enclosing_anchor : special_common_ancestor;
}

// DetermineParentTagAndUpdateLastClosed(): what goes around the copy whose last
// node is `last_closed`, or null.
Node* ParentToWrap(Node& last_closed) {
  Node* const parent = last_closed.ParentNode();
  if (last_closed.IsTextNode() && parent &&
      IsPresentationalHtmlElement(*parent)) {
    return parent;
  }
  if (IsTablePartElement(last_closed)) {
    if (Element* const table = EnclosingElementNamed(parent, u"table")) {
      return table;
    }
  }
  if (IsListItemTag(last_closed)) {
    for (Node* ancestor = parent; ancestor; ancestor = ancestor->ParentNode()) {
      if (IsOneOf(*ancestor, {u"ul", u"ol", u"dl"})) {
        return ancestor;
      }
    }
  }
  return nullptr;
}

}  // namespace

DocumentFragment* CopyParagraph(const Position& start, const Position& end) {
  DCHECK(start.IsNotNull());
  DCHECK(end.IsNotNull());
  ParagraphCopier copier(start, end);
  Node* const last_closed = copier.Traverse(start.NodeAsRangeFirstNode(),
                                            end.NodeAsRangePastLastNode());
  if (last_closed) {
    if (const Element* const highest = HighestAncestorToWrap(start, end)) {
      // Also include all of the ancestors of the last one up to this one.
      for (const Node* ancestor = last_closed->ParentNode(); ancestor;
           ancestor = ancestor->ParentNode()) {
        copier.Wrap(*ancestor);
        if (ancestor == highest) {
          break;
        }
      }
    } else if (const Node* const parent = ParentToWrap(*last_closed)) {
      copier.Wrap(*parent);
    }
  }
  RemoveScripting(copier.Fragment());
  return &copier.Fragment();
}

}  // namespace mitto
