// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2004-2011, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011, 2013 Apple Inc. All
// rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All rights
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
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/node.h"

#include <algorithm>
#include <utility>
#include <variant>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/attached_traversals.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/child_list_mutation_scope.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/document_type.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/editor_text_input.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/event_handler.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_collection.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/keyboard_event_manager.h"
#include "mitto/dom/layout_shift_tracker.h"
#include "mitto/dom/layout_tree_builder.h"
#include "mitto/dom/mutation_observer.h"
#include "mitto/dom/node_list.h"
#include "mitto/dom/node_lists_node_data.h"
#include "mitto/dom/processing_instruction.h"
#include "mitto/dom/selector_query.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_event.h"
#include "mitto/dom/ui_event.h"
#include "mitto/dom/user_agent_part.h"
#include "mitto/dom/window.h"
#include "mitto/layout/layout_object.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace {

constexpr char kHierarchyRequestError[] = "HierarchyRequestError";
constexpr char kNotFoundError[] = "NotFoundError";
constexpr char kUnsupportedMethod[] =
    "This node type does not support this method.";

// The walk of the insertion or removing steps that runs now, innermost
// first: each says whether its nodes are of a shadow tree that moves with its
// host, so that a script that runs during one, such as a frame's pagehide,
// whose own steps walk a tree of their own, never takes the flag of another.
// The DOM runs on one thread of each isolate.
struct NotificationWalk {
  // On the stack, as each walk is.
  RAW_PTR_EXCLUSION const NotificationWalk* outer;
  bool in_shadow_tree;
};
thread_local const NotificationWalk* g_notification_walk = nullptr;

// While it lives, its walk is the one that runs.
class NotificationWalkScope {
 public:
  explicit NotificationWalkScope(bool in_shadow_tree)
      : walk_{g_notification_walk, in_shadow_tree} {
    g_notification_walk = &walk_;
  }
  NotificationWalkScope(const NotificationWalkScope&) = delete;
  NotificationWalkScope& operator=(const NotificationWalkScope&) = delete;
  ~NotificationWalkScope() { g_notification_walk = walk_.outer; }

 private:
  const NotificationWalk walk_;
};

bool IsNodeInNodes(const Node* node,
                   const std::vector<bindings::NodeOrDOMString>& nodes) {
  for (const bindings::NodeOrDOMString& item : nodes) {
    if (const auto* other = std::get_if<Node*>(&item);
        other && *other == node) {
      return true;
    }
  }
  return false;
}

// Blink's CheckReferenceChildParent().
bool CheckReferenceChildParent(const Node& parent,
                               const Node* next,
                               const Node* old_child,
                               bindings::ExceptionState& exception_state) {
  if (next && next->ParentNode() != &parent) {
    exception_state.ThrowDOMException(
        kNotFoundError,
        "The node before which the new node is to be inserted is not a child "
        "of this node.");
    return false;
  }
  if (old_child && old_child->ParentNode() != &parent) {
    exception_state.ThrowDOMException(
        kNotFoundError, "The node to be replaced is not a child of this node.");
    return false;
  }
  return true;
}

// The nodes that inserting `nodes` inserts: a document fragment's children in
// its place.
NodeVector ChildrenOfFragments(const NodeVector& nodes) {
  NodeVector result;
  for (const cppgc::Persistent<Node>& node : nodes) {
    if (!node->IsDocumentFragmentNode()) {
      result.push_back(node);
      continue;
    }
    for (Node* child = node->FirstChild(); child;
         child = child->NextSibling()) {
      result.emplace_back(child);
    }
  }
  return result;
}

// Blink's Document::CanAcceptChild(): what a document can hold, one element
// and one doctype, the doctype first.
bool DocumentCanAcceptChildren(const Document& document,
                               const NodeVector& nodes,
                               const Node* next,
                               const Node* old_child,
                               bindings::ExceptionState& exception_state) {
  if (old_child && nodes.size() == 1 &&
      old_child->GetNodeType() == nodes[0]->GetNodeType()) {
    return true;
  }
  const NodeVector inserted = ChildrenOfFragments(nodes);
  int doctypes = 0;
  int elements = 0;
  bool doctype_after_reference = false;
  bool element_after_reference = false;
  bool saw_reference = false;
  for (Node* child = document.FirstChild(); child;
       child = child->NextSibling()) {
    if (child == old_child) {
      saw_reference = true;
      continue;
    }
    if (child == next) {
      saw_reference = true;
    }
    if (child->IsDocumentTypeNode()) {
      ++doctypes;
      doctype_after_reference = saw_reference;
    } else if (child->IsElementNode()) {
      ++elements;
      element_after_reference = saw_reference;
    }
  }
  for (const cppgc::Persistent<Node>& node : inserted) {
    switch (node->GetNodeType()) {
      case Node::kCommentNode:
      case Node::kProcessingInstructionNode:
        break;
      case Node::kDocumentTypeNode:
        ++doctypes;
        if (elements > 0 && !element_after_reference) {
          exception_state.ThrowDOMException(
              kHierarchyRequestError,
              "Can't insert a doctype after the root element.");
          return false;
        }
        break;
      case Node::kElementNode:
        ++elements;
        if (doctype_after_reference) {
          exception_state.ThrowDOMException(
              kHierarchyRequestError,
              "Can't insert an element before a doctype.");
          return false;
        }
        break;
      default:
        exception_state.ThrowDOMException(
            kHierarchyRequestError,
            base::StrCat({"Nodes of type '",
                          base::UTF16ToUTF8(node->NodeName()),
                          "' may not be inserted inside nodes of type "
                          "'#document'."}));
        return false;
    }
  }
  if (elements > 1 || doctypes > 1) {
    exception_state.ThrowDOMException(
        kHierarchyRequestError,
        base::StrCat({"Only one ", elements > 1 ? "element" : "doctype",
                      " on document allowed."}));
    return false;
  }
  return true;
}

// Blink's NodeTraversal::NextPostOrder() with nothing to stay within.
Node* NextInPostOrder(const Node& node) {
  Node* next = node.NextSibling();
  if (!next) {
    return node.ParentNode();
  }
  while (Node* const first_child = next->FirstChild()) {
    next = first_child;
  }
  return next;
}

bool AreEqualNodes(const Node& a, const Node& b) {
  if (a.GetNodeType() != b.GetNodeType()) {
    return false;
  }
  switch (a.GetNodeType()) {
    case Node::kDocumentTypeNode: {
      const auto& doctype_a = static_cast<const DocumentType&>(a);
      const auto& doctype_b = static_cast<const DocumentType&>(b);
      if (doctype_a.Name() != doctype_b.Name() ||
          doctype_a.PublicId() != doctype_b.PublicId() ||
          doctype_a.SystemId() != doctype_b.SystemId()) {
        return false;
      }
      break;
    }
    case Node::kElementNode: {
      const auto& element_a = static_cast<const Element&>(a);
      const auto& element_b = static_cast<const Element&>(b);
      if (element_a.NamespaceURI() != element_b.NamespaceURI() ||
          element_a.Prefix() != element_b.Prefix() ||
          element_a.LocalName() != element_b.LocalName() ||
          element_a.attributes().size() != element_b.attributes().size()) {
        return false;
      }
      for (const Element::Attribute& attribute : element_a.attributes()) {
        const std::u16string* other = element_b.FindAttribute(attribute.name);
        if (!other || *other != attribute.value) {
          return false;
        }
      }
      break;
    }
    case Node::kAttributeNode: {
      const auto& attr_a = static_cast<const Attr&>(a);
      const auto& attr_b = static_cast<const Attr&>(b);
      if (attr_a.NamespaceURI() != attr_b.NamespaceURI() ||
          attr_a.LocalName() != attr_b.LocalName() ||
          attr_a.Value() != attr_b.Value()) {
        return false;
      }
      break;
    }
    case Node::kProcessingInstructionNode:
      if (static_cast<const ProcessingInstruction&>(a).Target() !=
          static_cast<const ProcessingInstruction&>(b).Target()) {
        return false;
      }
      [[fallthrough]];
    case Node::kTextNode:
    case Node::kCdataSectionNode:
    case Node::kCommentNode:
      if (static_cast<const CharacterData&>(a).Data() !=
          static_cast<const CharacterData&>(b).Data()) {
        return false;
      }
      break;
    default:
      break;
  }
  const Node* child_a = a.FirstChild();
  const Node* child_b = b.FirstChild();
  while (child_a && child_b) {
    if (!AreEqualNodes(*child_a, *child_b)) {
      return false;
    }
    child_a = child_a->NextSibling();
    child_b = child_b->NextSibling();
  }
  return !child_a && !child_b;
}

}  // namespace

Node::Node(Document* document) : document_(document) {}

Node::~Node() = default;

void Node::Trace(cppgc::Visitor* visitor) const {
  EventTarget::Trace(visitor);
  visitor->Trace(parent_);
  visitor->Trace(first_child_);
  visitor->Trace(last_child_);
  visitor->Trace(previous_sibling_);
  visitor->Trace(next_sibling_);
  visitor->Trace(document_);
  visitor->Trace(child_nodes_);
  visitor->Trace(children_);
  visitor->Trace(node_lists_);
  visitor->Trace(mutation_observer_data_);
  visitor->Trace(manually_assigned_slot_);
  visitor->Trace(box_state_);
}

PseudoId Node::GetPseudoId() const {
  return kPseudoIdNone;
}

void NodeBoxState::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(box);
  visitor->Trace(parent);
}

void Node::SetNeedsNewBoxes() {
  // One that has never been in the tree gets its boxes when it comes there.
  if (box_state_.parent) {
    box_state_.needs_reattach = true;
    IncrementStyleVersion();
  }
}

NodeMutationObserverData& Node::EnsureMutationObserverData() {
  if (!mutation_observer_data_) {
    mutation_observer_data_ =
        bindings::MakeGarbageCollected<NodeMutationObserverData>();
  }
  return *mutation_observer_data_;
}

std::u16string Node::BaseURI() const {
  return base::UTF8ToUTF16(GetDocument().BaseUrl().spec());
}

NodeList* Node::ChildNodes() {
  if (!child_nodes_) {
    child_nodes_ = NodeList::CreateChildNodes(this);
  }
  return child_nodes_.Get();
}

HTMLCollection* Node::Children() {
  if (!children_) {
    children_ = HTMLCollection::Create(this, HTMLCollection::Type::kChildren);
  }
  return children_.Get();
}

void Node::SetDocumentToSelf(Document* document) {
  document_ = document;
}

bool Node::IsCharacterDataNode() const {
  const uint16_t type = GetNodeType();
  return type == kTextNode || type == kCommentNode ||
         type == kProcessingInstructionNode || type == kCdataSectionNode;
}

bool Node::IsConnected() const {
  return ShadowIncludingRoot().IsDocumentNode();
}

Document* Node::OwnerDocument() const {
  return IsDocumentNode() ? nullptr : document_.Get();
}

Element* Node::ParentElement() const {
  return parent_ && parent_->IsElementNode()
             ? static_cast<Element*>(parent_.Get())
             : nullptr;
}

std::optional<std::u16string> Node::NodeValue() const {
  return std::nullopt;
}

void Node::SetNodeValue(const std::optional<std::u16string>& value,
                        bindings::ExceptionState& exception_state) {
  // The DOM standard: setting it does nothing for a node whose value is null.
}

std::optional<std::u16string> Node::TextContentForBinding() const {
  if (IsElementNode() || IsDocumentFragmentNode()) {
    return DescendantTextContent();
  }
  return NodeValue();
}

void Node::SetTextContentForBinding(
    const std::optional<bindings::TrustedString>& value,
    bindings::ExceptionState& exception_state) {
  if (!IsElementNode() && !IsDocumentFragmentNode()) {
    SetNodeValue(
        value ? std::optional<std::u16string>(value->value) : std::nullopt,
        exception_state);
    return;
  }
  if (value) {
    SetTextContent(value->value);
  } else {
    SetTextContent(std::u16string());
  }
}

void Node::SetTextContent(const std::u16string& text) {
  // Blink leaves a sole Text child of the same text, not empty, as it is
  // while no mutation observer has observed a node of the document, which
  // could tell (crbug.com/41095015).
  if (Node* const child = FirstChild();
      child && !child->NextSibling() && child->IsTextNode() &&
      static_cast<const CharacterData*>(child)->Data() == text &&
      !text.empty() && !GetDocument().MayHaveMutationObservers()) {
    return;
  }
  // The DOM standard's "string replace all", one record for observers.
  const ChildListMutationScope mutation(*this);
  RemoveChildren();
  if (!text.empty()) {
    ParserAppendChild(Text::Create(GetDocument(), text));
  }
}

Node* Node::GetRootNode(const bindings::GetRootNodeOptions& options) {
  return options.composed ? &ShadowIncludingRoot() : &TreeRoot();
}

void Node::Normalize() {
  // Blink's Node::normalize(), in post-order: each empty Text node goes, and
  // each other one takes in the Text nodes that follow it, which go.
  Node* node = this;
  while (Node* const first_child = node->FirstChild()) {
    node = first_child;
  }
  // A CDATASection is no Text node to normalize, as Blink checks the type.
  while (node && node != this) {
    if (node->GetNodeType() != kTextNode) {
      node = NextInPostOrder(*node);
      continue;
    }
    auto* const text = static_cast<Text*>(node);
    if (text->Data().empty()) {
      node = NextInPostOrder(*text);
      text->ParentNode()->ParserRemoveChild(*text);
      continue;
    }
    while (Node* const next = text->NextSibling()) {
      if (next->GetNodeType() != kTextNode) {
        break;
      }
      auto* const next_text = static_cast<Text*>(next);
      if (!next_text->Data().empty()) {
        const uint32_t offset = text->Length();
        text->SetDataWithoutUpdate(text->Data() + next_text->Data());
        if (AttachedTraversals* const traversals =
                GetDocument().ExistingTraversals()) {
          traversals->DidMergeText(*text, *next_text, offset);
        }
        if (FrameSelection* const selection =
                GetDocument().ExistingFrameSelection()) {
          selection->DidMergeTextNodes(*text, *next_text, offset);
        }
        // Blink's DidModifyData() before the merged node goes: the parent
        // hears of the longer data, as a textarea moves its ranges by it.
        text->ParentNode()->ChildrenChanged(ChildrenChangeType::kTextChanged,
                                            *text, /*by_parser=*/false);
      }
      next_text->ParentNode()->ParserRemoveChild(*next_text);
    }
    node = NextInPostOrder(*text);
  }
}

Node* Node::CloneNode(bool deep, bindings::ExceptionState& exception_state) {
  // Blink's Node::cloneNode(): a shadow root is never cloned by itself.
  if (IsShadowRoot()) {
    exception_state.ThrowDOMException("NotSupportedError",
                                      "ShadowRoot nodes are not clonable.");
    return nullptr;
  }
  return Clone(GetDocument(), deep);
}

Node* Node::Clone(Document& document,
                  bool deep,
                  CustomElementRegistry* fallback_registry) const {
  return CloneInto(document, deep, nullptr, fallback_registry);
}

Node* Node::CloneInto(Document& document,
                      bool deep,
                      Node* parent,
                      CustomElementRegistry* fallback_registry) const {
  // Blink's Clone(): the copy and its cloning steps, then its place in its
  // parent, then its children, each placed before its own are copied.
  Node* copy = nullptr;
  {
    const Element::CloneFallbackRegistryScope fallback(fallback_registry);
    copy = CloneWithoutChildren(document);
  }
  const cppgc::Persistent<Node> held(copy);
  // Blink's Document::Clone(): a copy of a document takes a scoped fallback
  // registry.
  if (copy->IsDocumentNode() && fallback_registry &&
      !fallback_registry->IsGlobalRegistry()) {
    static_cast<Document*>(copy)->SetCustomElementRegistry(fallback_registry);
  }
  CloningSteps(*copy, deep);
  if (parent) {
    parent->ParserAppendChild(copy);
  }
  if (deep && IsContainerNode()) {
    // A document's copy is its children's node document. The children take
    // the fallback that was given, not the copy's registry.
    Document& children_document =
        copy->IsDocumentNode() ? static_cast<Document&>(*copy) : document;
    for (Node* child = FirstChild(); child; child = child->NextSibling()) {
      child->CloneInto(children_document, true, copy, fallback_registry);
    }
  }
  // A host's clonable shadow root, and all of its tree, whether or not the
  // copy takes the children, as Blink's Element::Clone() copies it last.
  if (IsElementNode()) {
    static_cast<const Element*>(this)->CloneShadowRootInto(
        static_cast<Element&>(*copy));
  }
  return copy;
}

bool Node::IsEqualNode(Node* other) const {
  return other && AreEqualNodes(*this, *other);
}

uint16_t Node::CompareDocumentPosition(Node* other) const {
  if (other == this) {
    return 0;
  }
  // Blink's Node::compareDocumentPosition(): an attribute stands for its
  // element, right after it and before its children.
  const Attr* const attr1 = GetNodeType() == kAttributeNode
                                ? static_cast<const Attr*>(this)
                                : nullptr;
  const Attr* const attr2 = other->GetNodeType() == kAttributeNode
                                ? static_cast<const Attr*>(other)
                                : nullptr;
  const Node* const start1 = attr1 ? attr1->OwnerElement() : this;
  const Node* const start2 = attr2 ? attr2->OwnerElement() : other;
  // Blink orders nodes of different trees by their addresses, so that the
  // answer stays the same for the two.
  const uint16_t disconnected =
      kDocumentPositionDisconnected | kDocumentPositionImplementationSpecific |
      (this > other ? kDocumentPositionPreceding : kDocumentPositionFollowing);
  if (!start1 || !start2 || &start1->TreeRoot() != &start2->TreeRoot()) {
    return disconnected;
  }
  if (attr1 && attr2 && start1 == start2) {
    // Two attributes of one element, in the order of its attributes.
    for (const Element::Attribute& attribute :
         static_cast<const Element*>(start1)->attributes()) {
      if (attr1->GetQualifiedName() == attribute.name) {
        return kDocumentPositionImplementationSpecific |
               kDocumentPositionFollowing;
      }
      if (attr2->GetQualifiedName() == attribute.name) {
        return kDocumentPositionImplementationSpecific |
               kDocumentPositionPreceding;
      }
    }
    return disconnected;
  }
  if (!attr1 && !attr2) {
    if (IsInclusiveAncestorOf(*other)) {
      return kDocumentPositionContainedBy | kDocumentPositionFollowing;
    }
    if (other->IsInclusiveAncestorOf(*this)) {
      return kDocumentPositionContains | kDocumentPositionPreceding;
    }
  } else if (!attr2) {
    // `other` holds this attribute when it holds or is its element, and
    // follows it when it is inside the element.
    if (other->IsInclusiveAncestorOf(*start1)) {
      return kDocumentPositionContains | kDocumentPositionPreceding;
    }
    if (start1->IsInclusiveAncestorOf(*other)) {
      return kDocumentPositionFollowing;
    }
  } else if (!attr1) {
    if (IsInclusiveAncestorOf(*start2)) {
      return kDocumentPositionContainedBy | kDocumentPositionFollowing;
    }
    if (start2->IsInclusiveAncestorOf(*this)) {
      return kDocumentPositionPreceding;
    }
  } else {
    if (start1->IsInclusiveAncestorOf(*start2)) {
      return kDocumentPositionFollowing;
    }
    if (start2->IsInclusiveAncestorOf(*start1)) {
      return kDocumentPositionPreceding;
    }
  }
  for (const Node* node = start2->NextInTree(nullptr); node;
       node = node->NextInTree(nullptr)) {
    if (node == start1) {
      return kDocumentPositionPreceding;
    }
  }
  return kDocumentPositionFollowing;
}

bool Node::Contains(const Node* other) const {
  return other && IsInclusiveAncestorOf(*other);
}

std::optional<std::u16string> Node::LookupPrefix(
    const std::optional<std::u16string>& namespace_uri) const {
  // Blink's Node::lookupPrefix().
  if (!namespace_uri || namespace_uri->empty()) {
    return std::nullopt;
  }
  const Element* context = nullptr;
  switch (GetNodeType()) {
    case kElementNode:
      context = static_cast<const Element*>(this);
      break;
    case kDocumentNode:
      context = static_cast<const Document*>(this)->DocumentElement();
      break;
    case kDocumentFragmentNode:
    case kDocumentTypeNode:
      break;
    case kAttributeNode:
      context = static_cast<const Attr*>(this)->OwnerElement();
      break;
    default:
      context = ParentElement();
      break;
  }
  return context ? context->LocateNamespacePrefix(*namespace_uri)
                 : std::nullopt;
}

std::optional<std::u16string> Node::LookupNamespaceURI(
    const std::optional<std::u16string>& prefix) const {
  // Blink's Node::lookupNamespaceURI(): an empty prefix is none.
  const std::optional<std::u16string> locate =
      prefix && prefix->empty() ? std::nullopt : prefix;
  const Element* context = nullptr;
  switch (GetNodeType()) {
    case kElementNode:
      context = static_cast<const Element*>(this);
      break;
    case kDocumentNode:
      context = static_cast<const Document*>(this)->DocumentElement();
      break;
    case kDocumentFragmentNode:
    case kDocumentTypeNode:
      break;
    case kAttributeNode:
      context = static_cast<const Attr*>(this)->OwnerElement();
      break;
    default:
      context = ParentElement();
      break;
  }
  return context ? context->LocateNamespace(locate) : std::nullopt;
}

bool Node::IsDefaultNamespace(
    const std::optional<std::u16string>& namespace_uri) const {
  const std::optional<std::u16string> expected =
      namespace_uri && namespace_uri->empty() ? std::nullopt : namespace_uri;
  return LookupNamespaceURI(std::nullopt) == expected;
}

bool Node::ChildTypeAllowed(uint16_t type) const {
  if (!IsElementNode() && !IsDocumentFragmentNode()) {
    return false;
  }
  return type == kElementNode || type == kTextNode || type == kCommentNode ||
         type == kProcessingInstructionNode || type == kCdataSectionNode;
}

bool Node::EnsurePreInsertionValidity(
    const NodeVector& nodes,
    const Node* next,
    const Node* old_child,
    bindings::ExceptionState& exception_state) const {
  if (IsDocumentNode()) {
    return CheckReferenceChildParent(*this, next, old_child, exception_state) &&
           DocumentCanAcceptChildren(static_cast<const Document&>(*this), nodes,
                                     next, old_child, exception_state);
  }
  for (const cppgc::Persistent<Node>& node : nodes) {
    if (node->IsContainerNode() &&
        node->IsHostIncludingInclusiveAncestorOf(*this)) {
      exception_state.ThrowDOMException(
          kHierarchyRequestError, "The new child element contains the parent.");
      return false;
    }
  }
  if (!CheckReferenceChildParent(*this, next, old_child, exception_state)) {
    return false;
  }
  for (const cppgc::Persistent<Node>& node : ChildrenOfFragments(nodes)) {
    if (!ChildTypeAllowed(node->GetNodeType())) {
      exception_state.ThrowDOMException(
          kHierarchyRequestError,
          base::StrCat({"Nodes of type '", base::UTF16ToUTF8(node->NodeName()),
                        "' may not be inserted inside nodes of type '",
                        base::UTF16ToUTF8(NodeName()), "'."}));
      return false;
    }
  }
  return true;
}

bool Node::EnsurePreInsertionValidity(
    Node* node,
    const Node* next,
    bindings::ExceptionState& exception_state) const {
  return EnsurePreInsertionValidity(NodeVector{node}, next, nullptr,
                                    exception_state);
}

void Node::InsertNodes(const NodeVector& nodes, Node* next) {
  NodeVector children;
  NodeVector post_connection;
  LinkNodes(nodes, next, children, post_connection);
  DidInsertNodes(children, post_connection, /*by_parser=*/false);
}

void Node::LinkNodes(const NodeVector& nodes,
                     Node* next,
                     NodeVector& children,
                     NodeVector& post_connection) {
  // Blink's ContainerNode::InsertBefore(): the nodes leave their parents
  // first, each with a record of its own, and a document fragment all its
  // children at once. Then InsertNodeVector(): each goes in, with a record of
  // all of them for observers, which the scope queues when it ends, and is
  // told so before the next.
  children = ChildrenOfFragments(nodes);
  for (const cppgc::Persistent<Node>& node : nodes) {
    if (node->IsDocumentFragmentNode()) {
      node->RemoveChildren();
    } else if (Node* const parent = node->ParentNode()) {
      parent->ParserRemoveChild(*node);
    }
  }
  ChildListMutationScope mutation(*this);
  for (const cppgc::Persistent<Node>& node : children) {
    LinkChild(*node, next);
    mutation.ChildAdded(*node);
    NotifyNodeInserted(*node, post_connection);
    slot_assignment::DidInsertChild(*node, /*from_parser=*/false);
  }
}

Node* Node::InsertBefore(Node* node,
                         Node* child,
                         bindings::ExceptionState& exception_state) {
  if (!IsContainerNode()) {
    exception_state.ThrowDOMException(kHierarchyRequestError,
                                      kUnsupportedMethod);
    return nullptr;
  }
  if (!child) {
    return AppendChild(node, exception_state);
  }
  const NodeVector nodes = {node};
  if (!EnsurePreInsertionValidity(nodes, child, nullptr, exception_state) ||
      !RemoveFocusBeforeInsertion(nodes, child, nullptr, exception_state)) {
    return node;
  }
  Node* next = child;
  if (next == node) {
    next = node->NextSibling();
  }
  InsertNodes(nodes, next);
  return node;
}

void Node::MoveBefore(Node* node,
                      Node* child,
                      bindings::ExceptionState& exception_state) {
  // A state-preserving atomic move, only if the node and the new parent are
  // both connected or both not, of one shadow-including root, so across a
  // shadow boundary too, and the node is an element or character data. The
  // rest of the checks are insertBefore()'s.
  if (IsConnected() != node->IsConnected() ||
      &ShadowIncludingRoot() != &node->ShadowIncludingRoot() ||
      !(node->IsElementNode() || node->IsCharacterDataNode())) {
    exception_state.ThrowDOMException(
        kHierarchyRequestError,
        "State-preserving atomic move cannot be performed on nodes "
        "participating in an invalid hierarchy.");
    return;
  }
  // No script runs during the move, so no move nests in another.
  Document& document = GetDocument();
  Node* const old_parent = node->ParentNode();
  document.SetStatePreservingAtomicMoveInProgress(true);
  InsertBefore(node, child, exception_state);
  document.SetStatePreservingAtomicMoveInProgress(false);
  if (exception_state.HadException()) {
    return;
  }
  DCHECK(old_parent);
  node->MovedFrom(*old_parent);
}

Node* Node::AppendChild(Node* node, bindings::ExceptionState& exception_state) {
  if (!IsContainerNode()) {
    exception_state.ThrowDOMException(kHierarchyRequestError,
                                      kUnsupportedMethod);
    return nullptr;
  }
  const NodeVector nodes = {node};
  if (!EnsurePreInsertionValidity(nodes, nullptr, nullptr, exception_state) ||
      !RemoveFocusBeforeInsertion(nodes, nullptr, nullptr, exception_state)) {
    return node;
  }
  InsertNodes(nodes, nullptr);
  return node;
}

Node* Node::ReplaceChild(Node* node,
                         Node* child,
                         bindings::ExceptionState& exception_state) {
  if (!IsContainerNode()) {
    exception_state.ThrowDOMException(kHierarchyRequestError,
                                      kUnsupportedMethod);
    return nullptr;
  }
  const NodeVector nodes = {node};
  if (!EnsurePreInsertionValidity(nodes, nullptr, child, exception_state) ||
      !RemoveFocusBeforeInsertion(nodes, nullptr, child, exception_state)) {
    return child;
  }
  Node* next = child->NextSibling();
  if (next == node) {
    next = node->NextSibling();
  }
  if (Node* const parent = node->ParentNode()) {
    parent->ParserRemoveChild(*node);
  }
  // The child that goes and the node that comes are one record, which goes
  // to observers before the post-connection steps, as in Blink.
  NodeVector children;
  NodeVector post_connection;
  {
    const ChildListMutationScope mutation(*this);
    if (child->ParentNode() == this) {
      ParserRemoveChild(*child);
    }
    LinkNodes(nodes, next, children, post_connection);
  }
  DidInsertNodes(children, post_connection, /*by_parser=*/false);
  return child;
}

Node* Node::RemoveChild(Node* child,
                        bindings::ExceptionState& exception_state) {
  if (!IsContainerNode()) {
    exception_state.ThrowDOMException(kNotFoundError, kUnsupportedMethod);
    return nullptr;
  }
  if (child->ParentNode() != this) {
    exception_state.ThrowDOMException(
        kNotFoundError, "The node to be removed is not a child of this node.");
    return nullptr;
  }
  const cppgc::Persistent<Node> held(child);
  GetDocument().RemoveFocusedElementOfSubtree(*child);
  // The events that the focus fires as it leaves can move the child.
  if (child->ParentNode() != this) {
    exception_state.ThrowDOMException(
        kNotFoundError,
        "The node to be removed is no longer a child of this node. Perhaps it "
        "was moved in a 'blur' event handler?");
    return nullptr;
  }
  ParserRemoveChild(*child);
  return child;
}

Element* Node::FirstElementChild() const {
  for (Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode()) {
      return static_cast<Element*>(child);
    }
  }
  return nullptr;
}

Element* Node::LastElementChild() const {
  for (Node* child = LastChild(); child; child = child->PreviousSibling()) {
    if (child->IsElementNode()) {
      return static_cast<Element*>(child);
    }
  }
  return nullptr;
}

uint32_t Node::ChildElementCount() const {
  uint32_t count = 0;
  for (Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode()) {
      ++count;
    }
  }
  return count;
}

Element* Node::PreviousElementSibling() const {
  for (Node* sibling = PreviousSibling(); sibling;
       sibling = sibling->PreviousSibling()) {
    if (sibling->IsElementNode()) {
      return static_cast<Element*>(sibling);
    }
  }
  return nullptr;
}

Element* Node::NextElementSibling() const {
  for (Node* sibling = NextSibling(); sibling;
       sibling = sibling->NextSibling()) {
    if (sibling->IsElementNode()) {
      return static_cast<Element*>(sibling);
    }
  }
  return nullptr;
}

NodeVector Node::ConvertNodeUnionsIntoNodes(
    const std::vector<bindings::NodeOrDOMString>& nodes,
    bindings::ExceptionState& exception_state) {
  NodeVector result;
  for (const bindings::NodeOrDOMString& item : nodes) {
    if (Node* const* node = std::get_if<Node*>(&item)) {
      if ((*node)->IsDocumentFragmentNode()) {
        // A fragment gives its children, which leave it, as in Blink, with
        // one record for its observers.
        const cppgc::Persistent<Node> fragment(*node);
        const ChildListMutationScope mutation(*fragment);
        while (Node* const child = fragment->FirstChild()) {
          result.emplace_back(child);
          fragment->ParserRemoveChild(*child);
        }
        continue;
      }
      result.emplace_back(*node);
    } else {
      result.emplace_back(
          Text::Create(GetDocument(), std::get<std::u16string>(item)));
    }
  }
  if (result.size() > 1) {
    // Each leaves its parent once, and a node given twice keeps its last place,
    // as in Blink, which erases the first of a pair.
    absl::flat_hash_set<const Node*> seen;
    CPPGC_PLUGIN_IGNORE("|result| holds them.")
    std::vector<Node*> duplicates;
    for (const cppgc::Persistent<Node>& node : result) {
      if (seen.insert(node.Get()).second) {
        // The focus leaves it first, whose events can move it away.
        node->Remove(exception_state);
        if (exception_state.HadException()) {
          return {};
        }
      } else {
        duplicates.push_back(node.Get());
      }
    }
    for (Node* duplicate : duplicates) {
      const auto first =
          std::find_if(result.begin(), result.end(),
                       [duplicate](const cppgc::Persistent<Node>& node) {
                         return node.Get() == duplicate;
                       });
      CHECK(first != result.end());
      result.erase(first);
    }
  }
  return result;
}

bool Node::RemoveFocusBeforeInsertion(
    const NodeVector& nodes,
    const Node* next,
    Node* old_child,
    bindings::ExceptionState& exception_state) {
  bool fired = false;
  const auto remove_focus = [&](Node& node) {
    Node* const parent = node.ParentNode();
    if (!parent || !node.GetDocument().RemoveFocusedElementOfSubtree(node)) {
      return true;
    }
    fired = true;
    if (node.ParentNode() == parent) {
      return true;
    }
    exception_state.ThrowDOMException(
        kNotFoundError,
        "The node to be removed is no longer a child of this node. Perhaps it "
        "was moved in a 'blur' event handler?");
    return false;
  };
  const cppgc::Persistent<Node> held_old_child(old_child);
  for (const cppgc::Persistent<Node>& node : nodes) {
    // A fragment's children are in no document's tree, so have no focus.
    if (!node->IsDocumentFragmentNode() && !remove_focus(*node)) {
      return false;
    }
  }
  if (old_child && !remove_focus(*old_child)) {
    return false;
  }
  // Blink's RecheckNodeInsertionStructuralPrereq() after the listeners ran.
  return !fired ||
         EnsurePreInsertionValidity(nodes, next, old_child, exception_state);
}

void Node::InsertNodeVector(const NodeVector& nodes,
                            Node* next,
                            bindings::ExceptionState& exception_state) {
  if (!EnsurePreInsertionValidity(nodes, next, nullptr, exception_state) ||
      !RemoveFocusBeforeInsertion(nodes, next, nullptr, exception_state)) {
    return;
  }
  if (nodes.size() == 1 && next == nodes[0].Get()) {
    next = next->NextSibling();
  }
  InsertNodes(nodes, next);
}

void Node::Prepend(const std::vector<bindings::NodeOrDOMString>& nodes,
                   bindings::ExceptionState& exception_state) {
  if (!IsContainerNode()) {
    exception_state.ThrowDOMException(kHierarchyRequestError,
                                      kUnsupportedMethod);
    return;
  }
  const NodeVector converted =
      ConvertNodeUnionsIntoNodes(nodes, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertNodeVector(converted, FirstChild(), exception_state);
}

void Node::Append(const std::vector<bindings::NodeOrDOMString>& nodes,
                  bindings::ExceptionState& exception_state) {
  if (!IsContainerNode()) {
    exception_state.ThrowDOMException(kHierarchyRequestError,
                                      kUnsupportedMethod);
    return;
  }
  const NodeVector converted =
      ConvertNodeUnionsIntoNodes(nodes, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  InsertNodeVector(converted, nullptr, exception_state);
}

void Node::ReplaceChildren(const std::vector<bindings::NodeOrDOMString>& nodes,
                           bindings::ExceptionState& exception_state) {
  if (!IsContainerNode()) {
    exception_state.ThrowDOMException(kHierarchyRequestError,
                                      kUnsupportedMethod);
    return;
  }
  const NodeVector converted =
      ConvertNodeUnionsIntoNodes(nodes, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  ReplaceChildren(converted, exception_state);
}

void Node::ReplaceChildren(const NodeVector& nodes,
                           bindings::ExceptionState& exception_state) {
  if (!IsContainerNode()) {
    exception_state.ThrowDOMException(kHierarchyRequestError,
                                      kUnsupportedMethod);
    return;
  }
  if (!EnsurePreInsertionValidity(nodes, nullptr, nullptr, exception_state)) {
    return;
  }
  // 3. Replace all with node within this. The events that fire as the focus
  // leaves a child can change what may go where, so the insertion checks the
  // nodes again, as Blink's AppendChildren() does.
  const ChildListMutationScope mutation(*this);
  RemoveChildren();
  InsertNodeVector(nodes, nullptr, exception_state);
}

void Node::Before(const std::vector<bindings::NodeOrDOMString>& nodes,
                  bindings::ExceptionState& exception_state) {
  Node* const parent = ParentNode();
  if (!parent) {
    return;
  }
  Node* viable_previous = PreviousSibling();
  while (viable_previous && IsNodeInNodes(viable_previous, nodes)) {
    viable_previous = viable_previous->PreviousSibling();
  }
  const NodeVector converted =
      ConvertNodeUnionsIntoNodes(nodes, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  parent->InsertNodeVector(
      converted,
      viable_previous ? viable_previous->NextSibling() : parent->FirstChild(),
      exception_state);
}

void Node::After(const std::vector<bindings::NodeOrDOMString>& nodes,
                 bindings::ExceptionState& exception_state) {
  Node* const parent = ParentNode();
  if (!parent) {
    return;
  }
  Node* viable_next = NextSibling();
  while (viable_next && IsNodeInNodes(viable_next, nodes)) {
    viable_next = viable_next->NextSibling();
  }
  const NodeVector converted =
      ConvertNodeUnionsIntoNodes(nodes, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  parent->InsertNodeVector(converted, viable_next, exception_state);
}

void Node::ReplaceWith(const std::vector<bindings::NodeOrDOMString>& nodes,
                       bindings::ExceptionState& exception_state) {
  Node* const parent = ParentNode();
  if (!parent) {
    return;
  }
  Node* viable_next = NextSibling();
  while (viable_next && IsNodeInNodes(viable_next, nodes)) {
    viable_next = viable_next->NextSibling();
  }
  const NodeVector converted =
      ConvertNodeUnionsIntoNodes(nodes, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  if (parent != ParentNode()) {
    parent->InsertNodeVector(converted, viable_next, exception_state);
    return;
  }
  // Blink's ContainerNode::ReplaceChild() for a vector of nodes.
  if (!parent->EnsurePreInsertionValidity(converted, nullptr, this,
                                          exception_state) ||
      !parent->RemoveFocusBeforeInsertion(converted, nullptr, this,
                                          exception_state)) {
    return;
  }
  Node* next = NextSibling();
  if (converted.size() == 1 && next == converted[0].Get()) {
    next = next->NextSibling();
  }
  if (converted.size() == 1) {
    if (Node* const old_parent = converted[0]->ParentNode()) {
      old_parent->ParserRemoveChild(*converted[0]);
    }
  }
  const cppgc::Persistent<Node> self(this);
  NodeVector children;
  NodeVector post_connection;
  {
    const ChildListMutationScope mutation(*parent);
    if (ParentNode() == parent) {
      parent->ParserRemoveChild(*this);
    }
    parent->LinkNodes(converted, next, children, post_connection);
  }
  parent->DidInsertNodes(children, post_connection, /*by_parser=*/false);
}

void Node::Remove(bindings::ExceptionState& exception_state) {
  if (Node* const parent = ParentNode()) {
    parent->RemoveChild(this, exception_state);
  }
}

Element* Node::QuerySelector(const std::u16string& selectors,
                             bindings::ExceptionState& exception_state) {
  const std::optional<SelectorQuery> query =
      SelectorQuery::Parse(selectors, *this, exception_state);
  if (!query) {
    return nullptr;
  }
  return query->QueryFirst(*this);
}

NodeList* Node::QuerySelectorAll(const std::u16string& selectors,
                                 bindings::ExceptionState& exception_state) {
  const std::optional<SelectorQuery> query =
      SelectorQuery::Parse(selectors, *this, exception_state);
  if (!query) {
    return nullptr;
  }
  const NodeVector found = query->QueryAll(*this);
  CPPGC_PLUGIN_IGNORE("|found| holds them.")
  std::vector<Node*> nodes;
  nodes.reserve(found.size());
  for (const cppgc::Persistent<Node>& node : found) {
    nodes.push_back(node.Get());
  }
  return NodeList::CreateStatic(nodes);
}

HTMLCollection* Node::GetElementsByTagName(
    const std::u16string& qualified_name) {
  return EnsureNodeLists().TagCollection(*this, qualified_name);
}

HTMLCollection* Node::GetElementsByTagNameNS(
    const std::optional<std::u16string>& namespace_uri,
    const std::u16string& local_name) {
  // Blink's ContainerNode::getElementsByTagNameNS(): "" is no namespace.
  return EnsureNodeLists().TagCollectionNS(
      *this,
      namespace_uri && namespace_uri->empty() ? std::nullopt : namespace_uri,
      local_name);
}

HTMLCollection* Node::GetElementsByClassName(
    const std::u16string& class_names) {
  return EnsureNodeLists().ClassCollection(*this, class_names);
}

NodeListsNodeData& Node::EnsureNodeLists() {
  if (!node_lists_) {
    node_lists_ = bindings::MakeGarbageCollected<NodeListsNodeData>();
  }
  return *node_lists_;
}

Node& Node::TreeRoot() const {
  const Node* node = this;
  while (node->ParentNode()) {
    node = node->ParentNode();
  }
  return const_cast<Node&>(*node);
}

bool Node::IsShadowRoot() const {
  return false;
}

// static
bool Node::IsNotifyingShadowTree() {
  return g_notification_walk && g_notification_walk->in_shadow_tree;
}

Node& Node::ShadowIncludingRoot() const {
  Node* root = &TreeRoot();
  while (root->IsShadowRoot()) {
    root = &static_cast<ShadowRoot*>(root)->Host()->TreeRoot();
  }
  return *root;
}

ShadowRoot* Node::ContainingShadowRoot() const {
  Node& root = TreeRoot();
  return root.IsShadowRoot() ? static_cast<ShadowRoot*>(&root) : nullptr;
}

bool Node::IsInUserAgentShadowRoot() const {
  const ShadowRoot* const shadow_root = ContainingShadowRoot();
  return shadow_root && shadow_root->IsUserAgent();
}

void Node::CollectShadowIncludingInclusiveDescendants(NodeVector& nodes) {
  for (Node* node = this; node; node = node->NextInTree(this)) {
    nodes.emplace_back(node);
    if (node->IsElementNode()) {
      if (ShadowRoot* const shadow_root =
              static_cast<Element*>(node)->GetShadowRoot()) {
        shadow_root->CollectShadowIncludingInclusiveDescendants(nodes);
      }
    }
  }
}

Node* Node::ParentOrShadowHostNode() const {
  if (IsShadowRoot()) {
    return static_cast<const ShadowRoot*>(this)->Host();
  }
  return ParentNode();
}

Element* Node::ParentOrShadowHostElement() const {
  if (parent_ && parent_->IsShadowRoot()) {
    return static_cast<const ShadowRoot*>(parent_.Get())->Host();
  }
  return ParentElement();
}

Node* Node::FlatTreeParent() const {
  Node* const parent = ParentNode();
  if (!parent) {
    return nullptr;
  }
  if (parent->IsShadowRoot()) {
    return static_cast<ShadowRoot*>(parent)->Host();
  }
  if (parent->IsElementNode()) {
    auto* const element = static_cast<Element*>(parent);
    if (element->GetShadowRoot()) {
      return slot_assignment::FindSlot(*this);
    }
    if (IsHiddenByUserAgent(*element, *this)) {
      return nullptr;
    }
    if (element->HasHTMLTagName(u"slot")) {
      auto* const slot = static_cast<HTMLSlotElement*>(element);
      if (slot->SupportsAssignment() && !slot->AssignedNodes().empty()) {
        return nullptr;
      }
    }
  }
  return parent;
}

HTMLSlotElement* Node::AssignedSlotForBinding() const {
  return slot_assignment::AssignedSlotForBinding(*this);
}

HTMLSlotElement* Node::ManuallyAssignedSlot() const {
  return manually_assigned_slot_.Get();
}

void Node::SetManuallyAssignedSlot(HTMLSlotElement* slot) {
  if (manually_assigned_slot_ != slot) {
    GetDocument().IncFlatTreeVersion();
    style_invalidation::DidChangeDocument(GetDocument());
  }
  manually_assigned_slot_ = slot;
}

Element* Node::FlatTreeParentElement() const {
  Node* const parent = FlatTreeParent();
  return parent && parent->IsElementNode() ? static_cast<Element*>(parent)
                                           : nullptr;
}

Element* Node::OwnerShadowHost() const {
  ShadowRoot* const root = ContainingShadowRoot();
  return root ? root->Host() : nullptr;
}

bool Node::IsHostIncludingInclusiveAncestorOf(const Node& node) const {
  for (const Node* ancestor = &node; ancestor;) {
    if (ancestor == this) {
      return true;
    }
    if (ancestor->ParentNode()) {
      ancestor = ancestor->ParentNode();
    } else if (ancestor->IsDocumentFragmentNode()) {
      ancestor = static_cast<const DocumentFragment*>(ancestor)->Host();
    } else {
      ancestor = nullptr;
    }
  }
  return false;
}

bool Node::IsShadowIncludingInclusiveAncestorOf(const Node& node) const {
  for (const Node* ancestor = &node; ancestor;
       ancestor = ancestor->ParentOrShadowHostNode()) {
    if (ancestor == this) {
      return true;
    }
  }
  return false;
}

bool Node::IsInclusiveAncestorOf(const Node& node) const {
  for (const Node* ancestor = &node; ancestor;
       ancestor = ancestor->ParentNode()) {
    if (ancestor == this) {
      return true;
    }
  }
  return false;
}

Node* Node::NextInTree(const Node* stay_within) const {
  if (Node* const child = FirstChild()) {
    return child;
  }
  return NextInTreeSkippingChildren(stay_within);
}

Node* Node::NextInTreeSkippingChildren(const Node* stay_within) const {
  for (const Node* node = this; node; node = node->ParentNode()) {
    if (node == stay_within) {
      return nullptr;
    }
    if (Node* const sibling = node->NextSibling()) {
      return sibling;
    }
  }
  return nullptr;
}

std::u16string Node::DescendantTextContent() const {
  std::u16string text;
  for (const Node* node = FirstChild(); node; node = node->NextInTree(this)) {
    if (node->IsTextNode()) {
      text += static_cast<const Text*>(node)->Data();
    }
  }
  return text;
}

std::u16string Node::ChildTextContent() const {
  std::u16string text;
  for (const Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsTextNode()) {
      text += static_cast<const Text*>(child)->Data();
    }
  }
  return text;
}

void Node::ListenersChanged(std::u16string_view type) {
  if (type == u"pointerrawupdate") {
    GetDocument().UpdatePointerRawUpdateNode(*this);
  }
  if (HasEventListeners(type)) {
    GetDocument().AddListenerTypeIfNeeded(type);
  }
}

void Node::SetTreeDocument(Document& document) {
  if (document_ == &document) {
    return;
  }
  const cppgc::Persistent<Document> old_document(document_.Get());
  // The node and each node inside it and the shadow trees that they host, as
  // Blink's TreeScopeAdopter moves a host's shadow root with it.
  NodeVector nodes;
  CollectShadowIncludingInclusiveDescendants(nodes);
  for (const cppgc::Persistent<Node>& node : nodes) {
    node->document_ = &document;
  }
  for (const cppgc::Persistent<Node>& node : nodes) {
    // Node::DidMoveToNewDocument(): the registrations of a node tell its new
    // document of their observers.
    if (NodeMutationObserverData* const data = node->MutationObserverData();
        data &&
        (!data->registry().empty() || !data->transient_registry().empty())) {
      document.AddMutationObserver();
    }
    if (node->HasEventListeners()) {
      document.AddAnimationListenersOf(*old_document);
      old_document->UpdatePointerRawUpdateNode(*node);
      document.UpdatePointerRawUpdateNode(*node);
    }
    node->DidMoveToNewDocument(*old_document);
  }
  if (AttachedTraversals* const traversals =
          old_document->ExistingTraversals()) {
    traversals->DidMoveTreeToNewDocument(*this, document);
  }
}

Node::InsertionNotificationRequest Node::InsertedInto(Node& insertion_point) {
  return InsertionNotificationRequest::kInsertionDone;
}

void Node::LinkChild(Node& child, Node* next) {
  CHECK(!child.ParentNode());
  IncrementDomTreeVersion();
  GetDocument().IncDOMTreeVersion();
  GetDocument().IncFlatTreeVersion();
  Document& new_document =
      IsDocumentNode() ? static_cast<Document&>(*this) : GetDocument();
  custom_element::TreeScopeMove registries(child, new_document, this);
  child.SetTreeDocument(new_document);
  child.parent_ = this;
  if (!next) {
    child.previous_sibling_ = last_child_;
    if (last_child_) {
      last_child_->next_sibling_ = &child;
    } else {
      first_child_ = &child;
    }
    last_child_ = &child;
  } else {
    CHECK_EQ(next->ParentNode(), this);
    child.next_sibling_ = next;
    child.previous_sibling_ = next->previous_sibling_;
    if (next->previous_sibling_) {
      next->previous_sibling_->next_sibling_ = &child;
    } else {
      first_child_ = &child;
    }
    next->previous_sibling_ = &child;
  }
  registries.Finish();
  style_invalidation::DidInsertChild(*this, child);
  if (AttachedTraversals* const traversals =
          child.GetDocument().ExistingTraversals()) {
    traversals->DidInsertNode(child);
  }
}

void Node::UnlinkChild(Node& child) {
  CHECK_EQ(child.ParentNode(), this);
  GetDocument().MoveStartingPointOutOf(child);
  if (FrameScrolling* const frame_scrolling =
          GetDocument().ExistingFrameScrolling();
      frame_scrolling && GetDocument().StatePreservingAtomicMoveInProgress()) {
    frame_scrolling->WillMoveInDocument(child);
  }
  if (LayoutShiftTracker* const tracker = GetDocument().GetLayoutShiftTracker();
      tracker && GetDocument().StatePreservingAtomicMoveInProgress()) {
    tracker->WillMove(child);
  }
  // Blink's keeps the boxes of a node that moveBefore() moves.
  DetachLayoutTree(child, GetDocument().StatePreservingAtomicMoveInProgress()
                              ? DetachKind::kForNewPlace
                              : DetachKind::kForGood);
  // Blink's RemoveBetween() adopts the child into its document's own tree.
  custom_element::TreeScopeMove registries(child, GetDocument(),
                                           /*new_tree=*/nullptr);
  IncrementDomTreeVersion();
  GetDocument().IncDOMTreeVersion();
  GetDocument().IncFlatTreeVersion();
  if (AttachedTraversals* const traversals =
          GetDocument().ExistingTraversals()) {
    traversals->NodeWillBeRemoved(child);
  }
  if (FrameSelection* const selection =
          GetDocument().ExistingFrameSelection()) {
    selection->NodeWillBeRemoved(child);
  }
  if (EventHandler* const event_handler = GetDocument().ExistingEventHandler();
      event_handler && child.IsConnected()) {
    event_handler->NodeWillBeRemoved(child);
  }
  if (child.previous_sibling_) {
    child.previous_sibling_->next_sibling_ = child.next_sibling_;
  } else {
    first_child_ = child.next_sibling_;
  }
  if (child.next_sibling_) {
    child.next_sibling_->previous_sibling_ = child.previous_sibling_;
  } else {
    last_child_ = child.previous_sibling_;
  }
  const Node* const previous = child.previous_sibling_;
  const Node* const next = child.next_sibling_;
  child.parent_ = nullptr;
  child.previous_sibling_ = nullptr;
  child.next_sibling_ = nullptr;
  registries.Finish();
  style_invalidation::DidRemoveChild(*this, child, previous, next);
}

void Node::NotifyNodeInserted(Node& child, NodeVector& post_connection) {
  // As Blink, a leaf that goes into a tree that is neither connected nor a
  // shadow tree is not told.
  const bool tell_leaves = IsConnected() || IsInShadowTree();
  NotifyNodeInsertedInternal(child, tell_leaves, /*in_shadow_tree=*/false,
                             post_connection);
}

void Node::NotifyNodeInsertedInternal(Node& root,
                                      bool tell_leaves,
                                      bool in_shadow_tree,
                                      NodeVector& post_connection) {
  const NotificationWalkScope walk(in_shadow_tree);
  for (Node* node = &root; node; node = node->NextInTree(&root)) {
    if (!tell_leaves && !node->IsContainerNode()) {
      continue;
    }
    // A node that moves does not run its post-insertion steps, which can run
    // a script.
    if (node->InsertedInto(*this) ==
            InsertionNotificationRequest::
                kInsertionShouldCallDidNotifySubtreeInsertions &&
        !GetDocument().StatePreservingAtomicMoveInProgress()) {
      post_connection.emplace_back(node);
    }
    if (node->IsElementNode()) {
      if (ShadowRoot* const shadow_root =
              static_cast<Element*>(node)->GetShadowRoot()) {
        NotifyNodeInsertedInternal(*shadow_root, tell_leaves,
                                   /*in_shadow_tree=*/true, post_connection);
      }
    }
  }
}

void Node::NotifyNodeRemoved(Node& root,
                             bool tell_leaves,
                             bool in_shadow_tree) {
  // A leaf is told only if it was connected or in a shadow tree, as Blink
  // skips one that is in no tree scope: every node of a shadow tree is.
  const NotificationWalkScope walk(in_shadow_tree);
  LayoutShiftTracker* const shift_tracker =
      GetDocument().StatePreservingAtomicMoveInProgress()
          ? nullptr
          : GetDocument().GetLayoutShiftTracker();
  for (Node* node = &root; node; node = node->NextInTree(&root)) {
    if (!tell_leaves && !node->IsContainerNode()) {
      continue;
    }
    if (shift_tracker) {
      shift_tracker->DidRemoveNode(*node);
    }
    node->RemovedFrom(*this);
    if (node->IsElementNode()) {
      if (ShadowRoot* const shadow_root =
              static_cast<Element*>(node)->GetShadowRoot()) {
        NotifyNodeRemoved(*shadow_root, /*tell_leaves=*/true,
                          /*in_shadow_tree=*/true);
      }
    }
  }
}

void Node::DidInsertNodes(const NodeVector& children,
                          const NodeVector& post_connection,
                          bool by_parser) {
  for (const cppgc::Persistent<Node>& child : children) {
    ChildrenChanged(child->IsElementNode()
                        ? ChildrenChangeType::kElementInserted
                        : ChildrenChangeType::kNonElementInserted,
                    *child, by_parser);
  }
  for (const cppgc::Persistent<Node>& node : post_connection) {
    if (node->IsConnected()) {
      node->DidNotifySubtreeInsertionsToDocument();
    }
  }
}

bool Node::CheckParserAcceptChild(const Node& child) const {
  if (!IsDocumentNode()) {
    return true;
  }
  // Document::CanAcceptChild() of an appended child, which comes after every
  // child the document has: any comment or processing instruction, an
  // element unless the document has one, and a doctype unless it has a
  // doctype or an element, without counting its children for each, as a
  // long run of them would.
  const Document& document = static_cast<const Document&>(*this);
  switch (child.GetNodeType()) {
    case kCommentNode:
    case kProcessingInstructionNode:
      return true;
    case kElementNode:
      return !document.DocumentElement();
    case kDocumentTypeNode:
      return !document.Doctype() && !document.DocumentElement();
    default:
      return false;
  }
}

void Node::ParserAppendChild(Node* child, bool from_parser) {
  if (!CheckParserAcceptChild(*child)) {
    return;
  }
  // A child that a constructor put elsewhere leaves there first, as Blink's
  // ParserAppendChild() takes it, once the parent accepts it.
  while (Node* const parent = child->ParentNode()) {
    parent->ParserRemoveChild(*child);
  }
  // Blink's check after the child leaves its parent, as parser insertions
  // skip the DOM's: a custom element's constructor, which a document's parser
  // runs, may have made the child hold this node, through a shadow root's
  // host too, and then it goes nowhere.
  if (child->IsHostIncludingInclusiveAncestorOf(*this)) {
    return;
  }
  LinkChild(*child, nullptr);
  ChildListMutationScope(*this).ChildAdded(*child);
  NodeVector post_connection;
  NotifyNodeInserted(*child, post_connection);
  slot_assignment::DidInsertChild(*child, from_parser);
  DidInsertNodes({child}, post_connection, from_parser);
}

void Node::ParserInsertBefore(Node* child, Node& next, bool from_parser) {
  if (!CheckParserAcceptChild(*child)) {
    return;
  }
  // Blink's check after the child leaves its parent, as parser insertions
  // skip the DOM's: a custom element's constructor, which a document's parser
  // runs, may have made the child hold this node, through a shadow root's
  // host too, and then it goes nowhere.
  if (child->IsHostIncludingInclusiveAncestorOf(*this)) {
    return;
  }
  LinkChild(*child, &next);
  ChildListMutationScope(*this).ChildAdded(*child);
  NodeVector post_connection;
  NotifyNodeInserted(*child, post_connection);
  slot_assignment::DidInsertChild(*child, from_parser);
  DidInsertNodes({child}, post_connection, from_parser);
}

void Node::ParserRemoveChild(Node& child) {
  RemoveChildChecking(child, /*check_slot_change=*/true);
}

void Node::RemoveChildChecking(Node& child, bool check_slot_change) {
  const cppgc::Persistent<Node> held(&child);
  // Blink's ContainerNode::WillRemoveChild(): a record for observers, and
  // the subtree observers of its ancestors follow it, and the slots that it
  // leaves signal their changes.
  ChildListMutationScope(*this).WillRemoveChild(child);
  NotifyMutationObserversNodeWillDetach(child);
  slot_assignment::SlotRemoval slot_removal(child, check_slot_change);
  UnlinkChild(child);
  NotifyNodeRemoved(child, IsConnected() || IsInShadowTree(),
                    /*in_shadow_tree=*/false);
  slot_removal.DidRemove();
  ChildrenChanged(child.IsElementNode()
                      ? ChildrenChangeType::kElementRemoved
                      : ChildrenChangeType::kNonElementRemoved,
                  child, /*by_parser=*/false);
}

void Node::RemoveChildren() {
  if (!FirstChild()) {
    return;
  }
  // The focus leaves first, which fires events, among the children only.
  GetDocument().RemoveFocusedElementOfSubtree(*this,
                                              /*among_children_only=*/true);
  // One record for all of them, as Blink's WillRemoveChildren() makes, which
  // checks the slots of all of them before any leaves.
  const ChildListMutationScope mutation(*this);
  slot_assignment::WillRemoveChildren(*this);
  GetDocument().MoveStartingPointOutOfChildrenOf(*this);
  const base::AutoReset<bool> removing_all_children(&removing_all_children_,
                                                    true);
  while (Node* const child = FirstChild()) {
    RemoveChildChecking(*child, /*check_slot_change=*/false);
  }
}

Node* Node::ToNode() {
  return this;
}

bool Node::HasActivationBehavior() const {
  return false;
}

EventDispatchHandlingState* Node::LegacyPreActivationBehavior(Event& event) {
  return nullptr;
}

bool Node::IsDisabledFormControl() const {
  return false;
}

DispatchEventResult Node::DispatchEventInternal(Event* event) {
  return EventDispatcher::DispatchEvent(*this, *event);
}

void Node::DispatchSimulatedClick() {
  EventDispatcher::DispatchSimulatedClick(*this);
}

void Node::DispatchSimulatedClick(Event& underlying_event) {
  EventDispatcher::DispatchSimulatedClick(*this, &underlying_event);
}

void Node::HandleLocalEvents(Event& event) {
  FireEventListeners(&event);
}

void Node::DefaultEventHandler(Event& event) {
  if (event.Target() != this) {
    return;
  }
  if (event.IsKeyboardEvent() &&
      (event.Type() == u"keydown" || event.Type() == u"keypress" ||
       event.Type() == u"keyup")) {
    if (Frame* const frame = GetDocument().GetFrame()) {
      KeyboardEventManager::DefaultKeyboardEventHandler(
          *frame, static_cast<KeyboardEvent&>(event));
    }
    return;
  }
  if (event.IsTextEvent() && event.Type() == u"textInput") {
    if (GetDocument().GetFrame()) {
      DefaultTextInputEventHandler(GetDocument(),
                                   static_cast<TextEvent&>(event));
    }
    return;
  }
  if (event.Type() != u"click") {
    return;
  }
  // Blink's DispatchDOMActivateEvent(): a UIEvent that bubbles as the click
  // does, so that it runs no activation behaviour of an ancestor where the
  // click would not, with the click's detail, which a simulated click leaves
  // at 0. Canceling it marks the click as handled, which runs no activation
  // behaviour.
  bindings::UIEventInit init;
  init.bubbles = event.Bubbles();
  init.cancelable = true;
  init.composed = event.Composed();
  init.view = GetDocument().DefaultView();
  init.detail =
      event.IsUIEvent() ? static_cast<const UIEvent&>(event).Detail() : 0;
  const cppgc::Persistent<UIEvent> activate(
      UIEvent::Create(u"DOMActivate", init));
  activate->SetUnderlyingEvent(&event);
  activate->SetTrusted(true);
  if (!IsConnected()) {
    activate->SetCopyEventPathFromUnderlyingEvent();
  }
  if (EventDispatcher::DispatchEvent(*this, *activate) !=
      DispatchEventResult::kNotCanceled) {
    event.SetDefaultHandled();
  }
}

v8::MaybeLocal<v8::Context> NodeWrapContext(v8::Isolate* isolate,
                                            const Node& node,
                                            v8::Local<v8::Context> context) {
  // The node's execution context: its document's window, or for a document
  // of no window the one that made it, as Blink's Document shares the
  // execution context of the window that created it.
  const Document& document = node.GetDocument();
  Window* const window = document.ContextWindow();
  if (!window || window == ExecutionContext::From(isolate, context)) {
    return context;
  }
  if (!window->GetFrame()) {
    // A window's own document has no execution context once the window has
    // lost its frame, as Blink's shut down Document has none, while one that
    // the window made keeps it, which ToScriptState() then finds no context
    // of.
    return document.DefaultView() == window ? context
                                            : v8::MaybeLocal<v8::Context>();
  }
  // ToScriptState() of the window: its frame's context.
  return window->ContextOfGlobalProxy(isolate);
}

}  // namespace mitto
