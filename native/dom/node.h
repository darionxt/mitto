// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004-2011, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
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
//
// The DOM's Node: a node of a document's tree, with its parent, children and
// siblings, and the DOM standard's algorithms that change a tree.
//
// It follows Blink's Node and ContainerNode, whose checks and messages a page
// sees: a node holds its tree with members on V8's C++ heap, as Blink's do on
// Oilpan, so a node and its wrapper live and die together, and a node that a
// page no longer reaches goes when nothing in a tree holds it. The members of
// ParentNode, ChildNode and NonDocumentTypeChildNode, which the IDL gives to
// Document, Element, CharacterData and DocumentType, are here, as Blink has
// most of them in Node.
//
// Upstream: third_party/blink/renderer/core/dom/node.h
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/container_node.h
// Upstream: third_party/blink/renderer/core/dom/container_node.cc

#ifndef MITTO_DOM_NODE_H_
#define MITTO_DOM_NODE_H_

#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/dom/event_target.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class CustomElementRegistry;
class Document;
class Element;
class Event;
class EventDispatchHandlingState;
class HTMLCollection;
class HTMLSlotElement;
class LayoutObject;
class Node;
class NodeList;
class NodeListsNodeData;
class NodeMutationObserverData;
class ShadowRoot;

// Nodes that C++ holds between allocations. A vector's buffer is not on the
// C++ heap, where the collector would see its members, so each is persistent.
using NodeVector = std::vector<cppgc::Persistent<Node>>;

// What the tree of boxes keeps of an element, a text or the document. All of it
// is as the last update of that tree left it (BoxTree), not as the DOM is now.
struct NodeBoxState {
  CPPGC_DISALLOW_NEW();

 public:
  void Trace(cppgc::Visitor* visitor) const;

  cppgc::Member<LayoutObject> box;
  // The parent in the flat tree, or null for a node that the last update did
  // not come to, such as one in `display: none`.
  cppgc::Member<Node> parent;
  // The node is to get its boxes anew, and so is something in it.
  bool needs_reattach = false;
  bool child_needs_reattach = false;
  // The data of a text have changed, which its box still has as they were.
  bool text_changed = false;
  // The element hides its content, which has styles and boxes even so, until
  // the next change: BoxTree::OpenHiddenContentAround().
  bool is_hidden_content_open : 1 = false;
  // Those are there for a read that asks for no layout, and go before the next
  // one. Only for content that is open.
  bool is_hidden_content_open_without_layout : 1 = false;
  // The last update took its box, as it is in hidden content. Blink keeps that.
  bool is_box_hidden : 1 = false;
};

class Node : public EventTarget {
 public:
  enum NodeType : uint16_t {
    kElementNode = 1,
    kAttributeNode = 2,
    kTextNode = 3,
    kCdataSectionNode = 4,
    kProcessingInstructionNode = 7,
    kCommentNode = 8,
    kDocumentNode = 9,
    kDocumentTypeNode = 10,
    kDocumentFragmentNode = 11,
  };

  // The values of compareDocumentPosition().
  enum DocumentPosition : uint16_t {
    kDocumentPositionDisconnected = 0x01,
    kDocumentPositionPreceding = 0x02,
    kDocumentPositionFollowing = 0x04,
    kDocumentPositionContains = 0x08,
    kDocumentPositionContainedBy = 0x10,
    kDocumentPositionImplementationSpecific = 0x20,
  };

  ~Node() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  virtual uint16_t GetNodeType() const = 0;
  virtual std::u16string NodeName() const = 0;
  // Whether its shadow-including root is a document, so that a node of a
  // shadow tree is connected when its host is.
  bool IsConnected() const;
  Document* OwnerDocument() const;
  Node* ParentNode() const { return parent_.Get(); }
  Element* ParentElement() const;
  bool HasChildren() const { return first_child_; }
  Node* FirstChild() const { return first_child_.Get(); }
  Node* LastChild() const { return last_child_.Get(); }
  Node* PreviousSibling() const { return previous_sibling_.Get(); }
  Node* NextSibling() const { return next_sibling_.Get(); }
  virtual std::optional<std::u16string> NodeValue() const;
  virtual void SetNodeValue(const std::optional<std::u16string>& value,
                            bindings::ExceptionState& exception_state);
  virtual std::optional<std::u16string> TextContentForBinding() const;
  // A TrustedScript gives its data, as any other string, as Blink's
  // setTextContentForBinding() takes it.
  virtual void SetTextContentForBinding(
      const std::optional<bindings::TrustedString>& value,
      bindings::ExceptionState& exception_state);
  // Blink's setTextContent() of an element or a document fragment: its
  // children replaced by a Text node of `text`, none for the empty string,
  // but for a sole Text child of the same text while the document has had no
  // mutation observer, which stays.
  void SetTextContent(const std::u16string& text);
  Node* GetRootNode(const bindings::GetRootNodeOptions& options);
  void Normalize();
  Node* CloneNode(bool deep, bindings::ExceptionState& exception_state);
  bool IsEqualNode(Node* other) const;
  bool IsSameNode(Node* other) const { return other == this; }
  uint16_t CompareDocumentPosition(Node* other) const;
  bool Contains(const Node* other) const;
  std::optional<std::u16string> LookupPrefix(
      const std::optional<std::u16string>& namespace_uri) const;
  std::optional<std::u16string> LookupNamespaceURI(
      const std::optional<std::u16string>& prefix) const;
  bool IsDefaultNamespace(
      const std::optional<std::u16string>& namespace_uri) const;
  Node* InsertBefore(Node* node,
                     Node* child,
                     bindings::ExceptionState& exception_state);
  // ParentNode's moveBefore(), as Blink's Node::moveBefore(): insertBefore()
  // as a state-preserving atomic move, of an element or character data in the
  // same tree, connected or not, which runs no removing or post-insertion
  // steps that would lose its state or run a script, and else a
  // HierarchyRequestError.
  void MoveBefore(Node* node,
                  Node* child,
                  bindings::ExceptionState& exception_state);
  Node* AppendChild(Node* node, bindings::ExceptionState& exception_state);
  Node* ReplaceChild(Node* node,
                     Node* child,
                     bindings::ExceptionState& exception_state);
  Node* RemoveChild(Node* child, bindings::ExceptionState& exception_state);

  // The node document's base URL.
  std::u16string BaseURI() const;
  // The same live list of the children on every read, as Blink keeps it.
  NodeList* ChildNodes();

  // The members of ParentNode, ChildNode and NonDocumentTypeChildNode.
  // The same live collection of the element children on every read.
  HTMLCollection* Children();
  Element* FirstElementChild() const;
  Element* LastElementChild() const;
  uint32_t ChildElementCount() const;
  Element* PreviousElementSibling() const;
  Element* NextElementSibling() const;
  void Prepend(const std::vector<bindings::NodeOrDOMString>& nodes,
               bindings::ExceptionState& exception_state);
  void Append(const std::vector<bindings::NodeOrDOMString>& nodes,
              bindings::ExceptionState& exception_state);
  void ReplaceChildren(const std::vector<bindings::NodeOrDOMString>& nodes,
                       bindings::ExceptionState& exception_state);
  // The same for `nodes` that hold each node once, as Blink's
  // ContainerNode::ReplaceChildren() of a VectorOf<Node> is: what
  // replaceChildren() does once it has converted its arguments.
  void ReplaceChildren(const NodeVector& nodes,
                       bindings::ExceptionState& exception_state);
  void Before(const std::vector<bindings::NodeOrDOMString>& nodes,
              bindings::ExceptionState& exception_state);
  void After(const std::vector<bindings::NodeOrDOMString>& nodes,
             bindings::ExceptionState& exception_state);
  void ReplaceWith(const std::vector<bindings::NodeOrDOMString>& nodes,
                   bindings::ExceptionState& exception_state);
  void Remove(bindings::ExceptionState& exception_state);
  Element* QuerySelector(const std::u16string& selectors,
                         bindings::ExceptionState& exception_state);
  // A static list of what matches, as Blink's StaticNodeList.
  NodeList* QuerySelectorAll(const std::u16string& selectors,
                             bindings::ExceptionState& exception_state);

  // The members of Document and Element that give live collections of the
  // elements under the node, the same while a page keeps one.
  HTMLCollection* GetElementsByTagName(const std::u16string& qualified_name);
  HTMLCollection* GetElementsByTagNameNS(
      const std::optional<std::u16string>& namespace_uri,
      const std::u16string& local_name);
  HTMLCollection* GetElementsByClassName(const std::u16string& class_names);
  // The cache of those collections.
  NodeListsNodeData& EnsureNodeLists();

  // What the DOM and the parser use.

  // The node document.
  Document& GetDocument() const { return *document_; }
  bool IsElementNode() const { return GetNodeType() == kElementNode; }
  // A CDATASection is a Text too, as Blink's IsTextNode() has it.
  bool IsTextNode() const {
    return GetNodeType() == kTextNode || GetNodeType() == kCdataSectionNode;
  }
  bool IsCommentNode() const { return GetNodeType() == kCommentNode; }
  bool IsDocumentNode() const { return GetNodeType() == kDocumentNode; }
  bool IsDocumentTypeNode() const { return GetNodeType() == kDocumentTypeNode; }
  bool IsDocumentFragmentNode() const {
    return GetNodeType() == kDocumentFragmentNode;
  }
  bool IsCharacterDataNode() const;
  // Whether it can have children: a document, a document fragment or an
  // element.
  bool IsContainerNode() const {
    return IsDocumentNode() || IsElementNode() || IsDocumentFragmentNode();
  }

  // The topmost ancestor, or this node: the root of its tree, which is a
  // shadow root for a node of a shadow tree.
  Node& TreeRoot() const;
  // The root of its tree, and then of its host's, and so on, as the DOM
  // standard's shadow-including root.
  Node& ShadowIncludingRoot() const;
  // Whether it is a shadow root, which a DocumentFragment may be.
  virtual bool IsShadowRoot() const;
  // The shadow root whose tree holds it, or null, as Blink's
  // ContainingShadowRoot().
  ShadowRoot* ContainingShadowRoot() const;
  bool IsInShadowTree() const { return ContainingShadowRoot(); }
  // Whether that is one of the user agent's own.
  bool IsInUserAgentShadowRoot() const;
  // Whether its tree is a document's, as Blink's IsInDocumentTree(): a node
  // of a shadow tree is connected but not in a document tree.
  bool IsInDocumentTree() const { return TreeRoot().IsDocumentNode(); }
  // The parent, or a shadow root's host, as Blink's ParentOrShadowHostNode().
  Node* ParentOrShadowHostNode() const;
  // The parent element, or the host of the shadow root that is the parent,
  // as Blink's ParentOrShadowHostElement().
  Element* ParentOrShadowHostElement() const;
  // The host of the shadow root whose tree holds it, or null.
  Element* OwnerShadowHost() const;
  // Blink's FlatTreeTraversal::Parent() and ParentElement(): a host's child
  // goes up to the slot that takes it, and is in no flat tree if none does; a
  // slot's own child, to the slot, unless the slot is in a shadow tree and
  // takes slottables; a shadow root's child, to the host. Where a tree of the
  // user agent's is not made (user_agent_part.h), what it has a slot for goes
  // up to its host, and what it has none for is in no flat tree.
  Node* FlatTreeParent() const;
  Element* FlatTreeParentElement() const;
  // Whether the insertion or removing steps that run now are those of the
  // nodes of a shadow tree that moves with its host, which are in no document
  // tree, so that a node need not walk up to learn it.
  static bool IsNotifyingShadowTree();
  // Appends this node, each node inside it, and each node of the shadow
  // trees that they host, in shadow-including tree order.
  void CollectShadowIncludingInclusiveDescendants(NodeVector& nodes);
  bool IsInclusiveAncestorOf(const Node& node) const;
  // The same, through the hosts of shadow roots.
  bool IsShadowIncludingInclusiveAncestorOf(const Node& node) const;
  // The same, going from a template's contents to the template: the DOM
  // standard's host-including inclusive ancestor, which insertion checks.
  bool IsHostIncludingInclusiveAncestorOf(const Node& node) const;
  // The slot that takes it as a slottable, if its parent's shadow tree is
  // open: assignedSlot (slot_assignment.h).
  HTMLSlotElement* AssignedSlotForBinding() const;
  // The slot whose assign() last took it, for manual slot assignment, which
  // holds it weakly, as Blink's FlatTreeNodeData does.
  HTMLSlotElement* ManuallyAssignedSlot() const;
  void SetManuallyAssignedSlot(HTMLSlotElement* slot);
  // The box that the last update of the tree of boxes gave it, or null. A
  // caller brings that tree up to date first
  // (Document::UpdateStyleAndLayoutTree()).
  LayoutObject* GetLayoutObject() const { return box_state_.box.Get(); }
  // Which pseudo-element it is, or kPseudoIdNone for every node of the DOM.
  virtual PseudoId GetPseudoId() const;
  // For the code that builds the tree.
  NodeBoxState& BoxState() { return box_state_; }
  const NodeBoxState& BoxState() const { return box_state_; }
  // Node::SetForceReattachLayoutTree(): the next update gives it its boxes
  // anew, as something that decides on them has changed and is no style.
  void SetNeedsNewBoxes();

  // The next node in tree order that is `stay_within` or inside it, or null.
  Node* NextInTree(const Node* stay_within) const;
  // The same, past this node's children.
  Node* NextInTreeSkippingChildren(const Node* stay_within) const;

  // The data of the Text nodes inside this one, in tree order: the DOM
  // standard's descendant text content.
  std::u16string DescendantTextContent() const;
  // The data of its Text children: the child text content.
  std::u16string ChildTextContent() const;

  // Appends `child`, which has no parent and may come from another document,
  // as the parser and the DOM's own algorithms do, without a page's checks,
  // but for what a document holds: a child that a document cannot hold goes
  // nowhere (CheckParserAcceptChild()). `from_parser` says that the HTML or
  // XML parser inserts it, whose slot checks go in the order of Blink's
  // ContainerNode::ParserAppendChild(), and which this node hears of as the
  // parser's (ChildrenChanged()).
  void ParserAppendChild(Node* child, bool from_parser = false);
  // Inserts `child`, which has no parent, before `next`, a child of this node,
  // as ParserAppendChild() appends it.
  void ParserInsertBefore(Node* child, Node& next, bool from_parser = false);
  // Takes `child` out of this node's children.
  void ParserRemoveChild(Node& child);
  // Takes out every child.
  void RemoveChildren();
  // Whether RemoveChildren() is taking out this node's children, all of
  // which Blink takes out before it tells the node, once, by ChildrenChanged()
  // of kAllChildrenRemoved.
  bool IsRemovingAllChildren() const { return removing_all_children_; }

  // The DOM standard's "ensure pre-insertion validity" of `node` before
  // `next`, with Blink's checks and messages, as Range's insertNode() runs it.
  bool EnsurePreInsertionValidity(
      Node* node,
      const Node* next,
      bindings::ExceptionState& exception_state) const;

  // A copy of this node, in `document`, with its children if `deep`. A copy
  // of an element of no custom element registry takes `fallback_registry`,
  // and a copy of a document a scoped one, as Blink's Clone() does.
  Node* Clone(Document& document,
              bool deep,
              CustomElementRegistry* fallback_registry = nullptr) const;
  // The same, appended to `parent` before its children are copied into it,
  // as Blink's Clone() with an append_to does, so that the insertion steps
  // of each copy, slots' among them, run in Blink's order.
  Node* CloneInto(Document& document,
                  bool deep,
                  Node* parent,
                  CustomElementRegistry* fallback_registry = nullptr) const;

  // EventTarget:
  Node* ToNode() override;

  // A click's activation behaviour, as Blink's Node splits the DOM
  // Standard's hooks (event_dispatcher.h): whether the node has any, its
  // legacy-pre-activation behaviour before the listeners run, which may hand
  // the rest a state, such as a checkbox's before it toggled, then what runs
  // before DOMActivate, which may mark the click as handled, and what runs
  // after it. A canceled click still runs the part before DOMActivate, which
  // reverts what legacy-pre-activation behaviour did.
  virtual bool HasActivationBehavior() const;
  virtual EventDispatchHandlingState* LegacyPreActivationBehavior(Event& event);
  virtual void RunActivationBehaviorBeforeDOMActivate(
      Event& event,
      EventDispatchHandlingState* state) {}
  virtual void RunActivationBehavior(Event& event,
                                     EventDispatchHandlingState* state) {}
  // Whether it is a form control that is disabled, which gets no simulated
  // click.
  virtual bool IsDisabledFormControl() const;
  // What runs once nothing canceled a trusted event or a click at this node
  // or below it, as Blink's Node::DefaultEventHandler(): a click at its
  // target fires DOMActivate there, and one that a listener cancels marks
  // the click as handled.
  virtual void DefaultEventHandler(Event& event);
  // Runs its listeners for an event that its place in the path has reached,
  // as Blink's Node::HandleLocalEvents() does; a form stops a descendant's
  // submit and reset events there.
  virtual void HandleLocalEvents(Event& event);
  // Fires the click of the HTML Standard's click(), as Blink's
  // DispatchSimulatedClick() does for a script, and the click that the user
  // agent fires for `underlying_event`, as a label does at its control
  // (event_dispatcher.h).
  void DispatchSimulatedClick();
  void DispatchSimulatedClick(Event& underlying_event);

  // The registrations of the MutationObservers that observe the node
  // (mutation_observer.h), null until the first.
  NodeMutationObserverData* MutationObserverData() const {
    return mutation_observer_data_.Get();
  }
  NodeMutationObserverData& EnsureMutationObserverData();

  // Gives this node and those inside it `document` as their node document,
  // and runs DidMoveToNewDocument() on each that moves, as Blink's
  // Document::AdoptIfNeeded() does.
  void SetTreeDocument(Document& document);

  // The DOM standard's insertion, removing, children changed and
  // post-connection steps, which a subclass gives itself, as Blink's Node and
  // ContainerNode call them: after every change to a tree, through the DOM's
  // algorithms and the parser's alike.

  // What InsertedInto() asks for.
  enum class InsertionNotificationRequest {
    kInsertionDone,
    // DidNotifySubtreeInsertionsToDocument() too, once every node that the
    // insertion inserts is in.
    kInsertionShouldCallDidNotifySubtreeInsertions,
  };
  // How a node's children changed.
  enum class ChildrenChangeType {
    kElementInserted,
    kNonElementInserted,
    kElementRemoved,
    kNonElementRemoved,
    // A child's character data changed.
    kTextChanged,
  };

  // Called on this node and each node inside it once the insertion that put
  // it into `insertion_point`'s tree is done, in tree order.
  virtual InsertionNotificationRequest InsertedInto(Node& insertion_point);
  // The post-connection steps of a node that asked for them and is still
  // connected, once every node of the insertion is in.
  virtual void DidNotifySubtreeInsertionsToDocument() {}
  // Called on this node and each node inside it once it has left
  // `insertion_point`, its old parent or an ancestor of it.
  virtual void RemovedFrom(Node& insertion_point) {}
  // Called on the node that MoveBefore() moved, and not on the nodes inside
  // it, once the move is done, with the parent it left, as Blink's
  // MovedFrom() is.
  virtual void MovedFrom(Node& old_parent) {}
  // Called once `child` has been inserted into this node's children or
  // removed from them, by the parser if `by_parser`, or once its character
  // data has changed.
  virtual void ChildrenChanged(ChildrenChangeType type,
                               Node& child,
                               bool by_parser) {}

 protected:
  // `document` is the node document, null for a Document itself, which then
  // calls SetDocumentToSelf().
  explicit Node(Document* document);

  void SetDocumentToSelf(Document* document);
  // Gives this node alone `document` as its node document, with none of the
  // rest of SetTreeDocument(), as a node of Blink whose tree scope moved to
  // another document has it.
  void SetDocumentWithoutAdopting(Document& document) { document_ = &document; }

  // A copy of this node alone, in `document`.
  virtual Node* CloneWithoutChildren(Document& document) const = 0;
  // The DOM standard's cloning steps, which Clone() runs on this node for its
  // `copy` after copying the children, as Blink's
  // CloneNonAttributePropertiesFrom() runs on the copy.
  virtual void CloningSteps(Node& copy, bool deep) const {}
  // What a node does once it and its tree move to another document, from
  // `old_document`, as Blink's Node::DidMoveToNewDocument().
  virtual void DidMoveToNewDocument(Document& old_document) {}

  // EventTarget: through the tree.
  DispatchEventResult DispatchEventInternal(Event* event) override;
  void ListenersChanged(std::u16string_view type) override;

 private:
  // The DOM standard's "ensure pre-insertion validity" with Blink's checks
  // and messages, for `nodes` inserted before `next` or in place of
  // `old_child`.
  bool EnsurePreInsertionValidity(
      const NodeVector& nodes,
      const Node* next,
      const Node* old_child,
      bindings::ExceptionState& exception_state) const;
  // What Blink's RemoveChild() does first for each of `nodes` that leaves a
  // parent to come here, and then for `old_child`, which they replace: the
  // focus leaves it, which fires events, unless a move keeps it. False, with
  // an exception, where a listener took one of them out of its parent, as
  // RemoveChild() throws then, or made the insertion invalid.
  bool RemoveFocusBeforeInsertion(const NodeVector& nodes,
                                  const Node* next,
                                  Node* old_child,
                                  bindings::ExceptionState& exception_state);
  // Whether a node of `type` may be a child of this one.
  bool ChildTypeAllowed(uint16_t type) const;
  // ContainerNode::CheckParserAcceptChild(): whether the parser's insertion
  // of `child` goes in, which into a document holds it to the document's
  // children, so that a second element or doctype, or a text, is dropped.
  bool CheckParserAcceptChild(const Node& child) const;
  // Inserts `nodes`, which are valid here, before `next`, or at the end. A
  // document fragment among them gives its children, which leave it, as the
  // DOM standard's insert does. Their record goes to observers before their
  // children changed and post-connection steps run, which may run a script,
  // as Blink's ChildListMutationScope ends before DidInsertNodeVector().
  void InsertNodes(const NodeVector& nodes, Node* next);
  // InsertNodes() up to the steps that DidInsertNodes() takes, for a caller
  // whose own record holds the insertion: the nodes that went in, into
  // `children`, and those that ask for post-connection steps.
  void LinkNodes(const NodeVector& nodes,
                 Node* next,
                 NodeVector& children,
                 NodeVector& post_connection);
  // Blink's ConvertNodeUnionsIntoNodes(): nodes for the arguments of append()
  // and the like, with a new Text node for each string. With more than one,
  // each leaves its parent first.
  NodeVector ConvertNodeUnionsIntoNodes(
      const std::vector<bindings::NodeOrDOMString>& nodes,
      bindings::ExceptionState& exception_state);
  // Blink's ContainerNode::InsertBefore() for a vector of nodes.
  void InsertNodeVector(const NodeVector& nodes,
                        Node* next,
                        bindings::ExceptionState& exception_state);
  // Puts `child`, which has no parent, among the children, before `next` or
  // at the end, and takes it out, telling no one.
  void LinkChild(Node& child, Node* next);
  void UnlinkChild(Node& child);
  // Blink's ContainerNode::NotifyNodeInserted(): InsertedInto() for `child`
  // and each node inside it, and inside the shadow trees that they host,
  // which collects into `post_connection` those that ask for their
  // post-connection steps.
  void NotifyNodeInserted(Node& child, NodeVector& post_connection);
  // The same with Blink's ContainerNode::NotifyNodeRemoved(): RemovedFrom()
  // for `child`, which has left this node's children, and each node inside it
  // and the shadow trees that they host, its leaves too if `tell_leaves`.
  // `in_shadow_tree` says whether `child` is a shadow root that moves with
  // its host (IsNotifyingShadowTree()).
  void NotifyNodeRemoved(Node& child, bool tell_leaves, bool in_shadow_tree);
  void NotifyNodeInsertedInternal(Node& root,
                                  bool tell_leaves,
                                  bool in_shadow_tree,
                                  NodeVector& post_connection);
  // Blink's ContainerNode::DidInsertNodeVector(): the children changed steps
  // of each of `children`, then the post-connection steps.
  void DidInsertNodes(const NodeVector& children,
                      const NodeVector& post_connection,
                      bool by_parser);
  // ParserRemoveChild(), whose slot checks of `child` before it leaves
  // RemoveChildren() runs for every child first.
  void RemoveChildChecking(Node& child, bool check_slot_change);

  cppgc::Member<Node> parent_;
  cppgc::Member<Node> first_child_;
  cppgc::Member<Node> last_child_;
  cppgc::Member<Node> previous_sibling_;
  cppgc::Member<Node> next_sibling_;
  cppgc::Member<Document> document_;
  cppgc::Member<NodeList> child_nodes_;
  cppgc::Member<HTMLCollection> children_;
  cppgc::Member<NodeListsNodeData> node_lists_;
  cppgc::Member<NodeMutationObserverData> mutation_observer_data_;
  cppgc::WeakMember<HTMLSlotElement> manually_assigned_slot_;
  NodeBoxState box_state_;
  bool removing_all_children_ = false;
};

// [NodeWrapInOwnContext]: the context in which a binding wraps a node whose
// realm is that of `node`'s document, as bind_gen picks the ScriptState for
// it: `context`, unless the document is of another window, whose context it
// is then, while that window is its frame's, and none after for a document
// that the window made, where Blink gives null.
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/interface.py
// Upstream: third_party/blink/renderer/bindings/scripts/bind_gen/blink_v8_bridge.py
v8::MaybeLocal<v8::Context> NodeWrapContext(v8::Isolate* isolate,
                                            const Node& node,
                                            v8::Local<v8::Context> context);

}  // namespace mitto

#endif  // MITTO_DOM_NODE_H_
