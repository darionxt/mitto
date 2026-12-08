// Copyright (C) 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006, 2009 Apple Inc.
// Copyright (C) 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
// IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
// OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
// IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
// INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
// NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/xpath_step.h"

#include <utility>
#include <vector>

#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/dom/attr.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/xpath_node_set.h"
#include "mitto/dom/xpath_predicate.h"
#include "mitto/dom/xpath_util.h"

namespace mitto::xpath {

namespace {

constexpr char16_t kStar[] = u"*";

bool IsAttributeNode(const Node* node) {
  return node->GetNodeType() == Node::kAttributeNode;
}

// Moves the items of `from` to the end of `to`, leaving `from` empty.
template <typename T>
void MoveItems(HeapVector<T>& from, HeapVector<T>& to) {
  for (T* const item : from.ToVector()) {
    to.push_back(item);
  }
  from.clear();
}

// The node before `node` in tree order, or null, as Blink's
// NodeTraversal::Previous() has it.
Node* PreviousInTree(const Node& node) {
  Node* previous = node.PreviousSibling();
  if (!previous) {
    return node.ParentNode();
  }
  while (Node* const last = previous->LastChild()) {
    previous = last;
  }
  return previous;
}

// The node test without the merged predicates.
bool NodeMatchesBasicTest(Node* node,
                          Step::Axis axis,
                          const Step::NodeTest& node_test) {
  switch (node_test.GetKind()) {
    case Step::NodeTest::kTextNodeTest:
      return node->GetNodeType() == Node::kTextNode ||
             node->GetNodeType() == Node::kCdataSectionNode;
    case Step::NodeTest::kCommentNodeTest:
      return node->GetNodeType() == Node::kCommentNode;
    case Step::NodeTest::kProcessingInstructionNodeTest: {
      const std::u16string& name = node_test.Data();
      return node->GetNodeType() == Node::kProcessingInstructionNode &&
             (name.empty() || node->NodeName() == name);
    }
    case Step::NodeTest::kAnyNodeTest:
      return true;
    case Step::NodeTest::kNameTest: {
      const std::u16string& name = node_test.Data();
      const std::optional<std::u16string>& namespace_uri =
          node_test.NamespaceURI();
      const bool namespace_empty = !namespace_uri || namespace_uri->empty();

      if (axis == Step::kAttributeAxis) {
        auto* const attr = static_cast<Attr*>(node);
        // Namespace declarations are no attributes in XPath.
        if (attr->NamespaceURI() == html_names::kXmlnsNamespace) {
          return false;
        }
        if (name == kStar) {
          return namespace_empty || attr->NamespaceURI() == namespace_uri;
        }
        if (attr->GetDocument().IsHTMLDocument() && attr->OwnerElement() &&
            attr->OwnerElement()->IsHTMLElement() && !namespace_uri &&
            !attr->NamespaceURI()) {
          return base::EqualsCaseInsensitiveASCII(attr->LocalName(), name);
        }
        return attr->LocalName() == name &&
               attr->NamespaceURI() == namespace_uri;
      }

      // The namespace axis has no nodes, so nothing tests them. Every other
      // axis's principal node type is the element.
      if (!node->IsElementNode()) {
        return false;
      }
      auto* const element = static_cast<Element*>(node);
      if (name == kStar) {
        return namespace_empty || namespace_uri == element->NamespaceURI();
      }
      if (element->GetDocument().IsHTMLDocument()) {
        if (element->IsHTMLElement()) {
          // A name without a namespace matches an HTML element in an HTML
          // document, though it is in the XHTML namespace, ignoring case.
          return base::EqualsCaseInsensitiveASCII(element->LocalName(), name) &&
                 (!namespace_uri || namespace_uri == element->NamespaceURI());
        }
        // A name without a prefix matches no element of no namespace, as the
        // HTML Standard has it.
        return element->LocalName() == name &&
               namespace_uri == element->NamespaceURI() && namespace_uri;
      }
      return element->LocalName() == name &&
             namespace_uri == element->NamespaceURI();
    }
  }
  NOTREACHED();
}

bool NodeMatches(EvaluationContext& evaluation_context,
                 Node* node,
                 Step::Axis axis,
                 const Step::NodeTest& node_test) {
  if (!NodeMatchesBasicTest(node, axis, node_test)) {
    return false;
  }
  // Only the first merged predicate may read the position.
  ++evaluation_context.position;
  for (size_t i = 0; i < node_test.MergedPredicates().size(); ++i) {
    evaluation_context.node = node;
    // The size is not set: no merged predicate reads it.
    if (!node_test.MergedPredicates()[i]->Evaluate(evaluation_context)) {
      return false;
    }
  }
  return true;
}

}  // namespace

Step::NodeTest::NodeTest(Kind kind,
                         std::u16string data,
                         std::optional<std::u16string> namespace_uri)
    : kind_(kind),
      data_(std::move(data)),
      namespace_uri_(std::move(namespace_uri)) {}

Step::NodeTest::~NodeTest() = default;

void Step::NodeTest::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(merged_predicates_);
}

void Step::NodeTest::AssignTest(const NodeTest& other) {
  kind_ = other.kind_;
  data_ = other.data_;
  namespace_uri_ = other.namespace_uri_;
}

Step::Step(Axis axis, NodeTest* node_test, HeapVector<Predicate>* predicates)
    : axis_(axis), node_test_(node_test) {
  if (predicates) {
    MoveItems(*predicates, predicates_);
  }
}

Step::~Step() = default;

void Step::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(node_test_);
  visitor->Trace(predicates_);
  ParseNode::Trace(visitor);
}

void Step::Optimize() {
  // A predicate that reads neither the size nor, unless it is the first, the
  // position runs while the axis is walked, so that "foo[@bar]" builds no
  // set of every "foo". Blink moves them while no other predicate has stayed,
  // so a first run of them moves.
  HeapVector<Predicate>& merged = GetNodeTest().MergedPredicates();
  bool merged_empty = merged.empty();
  size_t moving = 0;
  for (; moving < predicates_.size(); ++moving) {
    const Predicate* const predicate = predicates_[moving];
    if ((predicate->IsContextPositionSensitive() && !merged_empty) ||
        predicate->IsContextSizeSensitive()) {
      break;
    }
    merged_empty = false;
  }
  // The step's list holds each until it is in the test's, as allocating may
  // run the collector.
  for (size_t i = 0; i < moving; ++i) {
    merged.push_back(predicates_[i]);
  }
  size_t index = 0;
  predicates_.EraseIf(
      [&index, moving](Predicate*) { return index++ < moving; });
}

bool OptimizeStepPair(Step* first, Step* second) {
  if (first->axis_ != Step::kDescendantOrSelfAxis ||
      first->GetNodeTest().GetKind() != Step::NodeTest::kAnyNodeTest ||
      !first->predicates_.empty() ||
      !first->GetNodeTest().MergedPredicates().empty()) {
    return false;
  }
  // "//", which is /descendant-or-self::node()/, and then child::NodeTest,
  // is /descendant::NodeTest.
  if (second->axis_ != Step::kChildAxis ||
      !second->PredicatesAreContextListInsensitive()) {
    return false;
  }
  first->axis_ = Step::kDescendantAxis;
  first->GetNodeTest().AssignTest(second->GetNodeTest());
  // The first step's lists are empty, so it takes the second's.
  MoveItems(second->GetNodeTest().MergedPredicates(),
            first->GetNodeTest().MergedPredicates());
  MoveItems(second->predicates_, first->predicates_);
  first->Optimize();
  return true;
}

bool Step::PredicatesAreContextListInsensitive() const {
  for (size_t i = 0; i < predicates_.size(); ++i) {
    if (predicates_[i]->IsContextPositionSensitive() ||
        predicates_[i]->IsContextSizeSensitive()) {
      return false;
    }
  }
  const HeapVector<Predicate>& merged = GetNodeTest().MergedPredicates();
  for (size_t i = 0; i < merged.size(); ++i) {
    if (merged[i]->IsContextPositionSensitive() ||
        merged[i]->IsContextSizeSensitive()) {
      return false;
    }
  }
  return true;
}

void Step::Evaluate(EvaluationContext& evaluation_context,
                    Node* context,
                    NodeSet& nodes) const {
  evaluation_context.position = 0;
  NodesInAxis(evaluation_context, context, nodes);

  // The predicates that could not be merged into the node test.
  for (size_t i = 0; i < predicates_.size(); ++i) {
    Predicate* const predicate = predicates_[i];
    NodeSet* const new_nodes = NodeSet::Create();
    if (!nodes.IsSorted()) {
      new_nodes->MarkSorted(false);
    }
    for (size_t j = 0; j < nodes.size(); ++j) {
      Node* const node = nodes[j];
      evaluation_context.node = node;
      evaluation_context.size = nodes.size();
      evaluation_context.position = j + 1;
      if (predicate->Evaluate(evaluation_context)) {
        new_nodes->Append(node);
      }
    }
    nodes.Swap(*new_nodes);
  }
}

// The nodes come in the axis's order, and pass the test and the merged
// predicates.
void Step::NodesInAxis(EvaluationContext& evaluation_context,
                       Node* context,
                       NodeSet& nodes) const {
  const NodeTest& test = GetNodeTest();
  switch (axis_) {
    case kChildAxis:
      // An attribute has no children in XPath.
      if (IsAttributeNode(context)) {
        return;
      }
      for (Node* n = context->FirstChild(); n; n = n->NextSibling()) {
        if (NodeMatches(evaluation_context, n, kChildAxis, test)) {
          nodes.Append(n);
        }
      }
      return;

    case kDescendantAxis:
      if (IsAttributeNode(context)) {
        return;
      }
      for (Node* n = context->FirstChild(); n; n = n->NextInTree(context)) {
        if (NodeMatches(evaluation_context, n, kDescendantAxis, test)) {
          nodes.Append(n);
        }
      }
      return;

    case kParentAxis: {
      Node* const parent = IsAttributeNode(context)
                               ? static_cast<Attr*>(context)->OwnerElement()
                               : context->ParentNode();
      if (parent &&
          NodeMatches(evaluation_context, parent, kParentAxis, test)) {
        nodes.Append(parent);
      }
      return;
    }

    case kAncestorAxis: {
      Node* n = context;
      if (IsAttributeNode(context) &&
          static_cast<Attr*>(context)->OwnerElement()) {
        n = static_cast<Attr*>(context)->OwnerElement();
        if (NodeMatches(evaluation_context, n, kAncestorAxis, test)) {
          nodes.Append(n);
        }
      }
      for (n = n->ParentNode(); n; n = n->ParentNode()) {
        if (NodeMatches(evaluation_context, n, kAncestorAxis, test)) {
          nodes.Append(n);
        }
      }
      nodes.MarkSorted(false);
      return;
    }

    case kFollowingSiblingAxis:
      if (IsAttributeNode(context)) {
        return;
      }
      for (Node* n = context->NextSibling(); n; n = n->NextSibling()) {
        if (NodeMatches(evaluation_context, n, kFollowingSiblingAxis, test)) {
          nodes.Append(n);
        }
      }
      return;

    case kPrecedingSiblingAxis:
      if (IsAttributeNode(context)) {
        return;
      }
      for (Node* n = context->PreviousSibling(); n; n = n->PreviousSibling()) {
        if (NodeMatches(evaluation_context, n, kPrecedingSiblingAxis, test)) {
          nodes.Append(n);
        }
      }
      nodes.MarkSorted(false);
      return;

    case kFollowingAxis: {
      if (IsAttributeNode(context) &&
          static_cast<Attr*>(context)->OwnerElement()) {
        // Everything after the element in tree order, its children first,
        // since an attribute comes before them.
        Element* const owner = static_cast<Attr*>(context)->OwnerElement();
        for (Node* p = owner->NextInTree(nullptr); p;
             p = p->NextInTree(nullptr)) {
          if (NodeMatches(evaluation_context, p, kFollowingAxis, test)) {
            nodes.Append(p);
          }
        }
        return;
      }
      for (Node* p = context; !IsRootDomNode(p); p = p->ParentNode()) {
        for (Node* n = p->NextSibling(); n; n = n->NextSibling()) {
          if (NodeMatches(evaluation_context, n, kFollowingAxis, test)) {
            nodes.Append(n);
          }
          for (Node* c = n->FirstChild(); c; c = c->NextInTree(n)) {
            if (NodeMatches(evaluation_context, c, kFollowingAxis, test)) {
              nodes.Append(c);
            }
          }
        }
      }
      return;
    }

    case kPrecedingAxis: {
      if (IsAttributeNode(context) &&
          static_cast<Attr*>(context)->OwnerElement()) {
        context = static_cast<Attr*>(context)->OwnerElement();
      }
      Node* n = context;
      while (Node* const parent = n->ParentNode()) {
        for (n = PreviousInTree(*n); n != parent; n = PreviousInTree(*n)) {
          if (NodeMatches(evaluation_context, n, kPrecedingAxis, test)) {
            nodes.Append(n);
          }
        }
        n = parent;
      }
      nodes.MarkSorted(false);
      return;
    }

    case kAttributeAxis: {
      if (!context->IsElementNode()) {
        return;
      }
      auto* const context_element = static_cast<Element*>(context);
      // Makes no node of an attribute that the test cannot match.
      if (test.GetKind() == NodeTest::kNameTest && test.Data() != kStar) {
        // getAttributeNodeNS() does not ignore case for an HTML element in
        // an HTML document, so a name without a prefix takes
        // getAttributeNode().
        Attr* const attr = test.NamespaceURI()
                               ? context_element->GetAttributeNodeNS(
                                     test.NamespaceURI(), test.Data())
                               : context_element->GetAttributeNode(test.Data());
        if (attr && attr->NamespaceURI() != html_names::kXmlnsNamespace &&
            NodeMatches(evaluation_context, attr, kAttributeAxis, test)) {
          nodes.Append(attr);
        }
        return;
      }
      std::vector<QualifiedName> names;
      for (const Element::Attribute& attribute :
           context_element->attributes()) {
        names.push_back(attribute.name);
      }
      for (const QualifiedName& name : names) {
        Attr* const attr = context_element->EnsureAttr(name);
        if (NodeMatches(evaluation_context, attr, kAttributeAxis, test)) {
          nodes.Append(attr);
        }
      }
      return;
    }

    case kNamespaceAxis:
      // Blink has no namespace nodes.
      return;

    case kSelfAxis:
      if (NodeMatches(evaluation_context, context, kSelfAxis, test)) {
        nodes.Append(context);
      }
      return;

    case kDescendantOrSelfAxis:
      if (NodeMatches(evaluation_context, context, kDescendantOrSelfAxis,
                      test)) {
        nodes.Append(context);
      }
      if (IsAttributeNode(context)) {
        return;
      }
      for (Node* n = context->FirstChild(); n; n = n->NextInTree(context)) {
        if (NodeMatches(evaluation_context, n, kDescendantOrSelfAxis, test)) {
          nodes.Append(n);
        }
      }
      return;

    case kAncestorOrSelfAxis: {
      if (NodeMatches(evaluation_context, context, kAncestorOrSelfAxis, test)) {
        nodes.Append(context);
      }
      Node* n = context;
      if (IsAttributeNode(context) &&
          static_cast<Attr*>(context)->OwnerElement()) {
        n = static_cast<Attr*>(context)->OwnerElement();
        if (NodeMatches(evaluation_context, n, kAncestorOrSelfAxis, test)) {
          nodes.Append(n);
        }
      }
      for (n = n->ParentNode(); n; n = n->ParentNode()) {
        if (NodeMatches(evaluation_context, n, kAncestorOrSelfAxis, test)) {
          nodes.Append(n);
        }
      }
      nodes.MarkSorted(false);
      return;
    }
  }
  NOTREACHED();
}

}  // namespace mitto::xpath
