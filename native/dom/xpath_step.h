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
//
// A step of an XPath location path: an axis, a node test and predicates, as
// Blink's xpath::Step evaluates them, with HTML's rules for names in an HTML
// document. The namespace axis gives nothing, as in Blink.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_step.h
// Upstream: third_party/blink/renderer/core/xml/xpath_step.cc

#ifndef MITTO_DOM_XPATH_STEP_H_
#define MITTO_DOM_XPATH_STEP_H_

#include <optional>
#include <string>

#include "mitto/dom/heap_vector.h"
#include "mitto/dom/xpath_expression_node.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Node;

namespace xpath {

class NodeSet;
class Predicate;

class Step final : public ParseNode {
 public:
  enum Axis {
    kAncestorAxis,
    kAncestorOrSelfAxis,
    kAttributeAxis,
    kChildAxis,
    kDescendantAxis,
    kDescendantOrSelfAxis,
    kFollowingAxis,
    kFollowingSiblingAxis,
    kNamespaceAxis,
    kParentAxis,
    kPrecedingAxis,
    kPrecedingSiblingAxis,
    kSelfAxis
  };

  class NodeTest final : public cppgc::GarbageCollected<NodeTest> {
   public:
    enum Kind {
      kTextNodeTest,
      kCommentNodeTest,
      kProcessingInstructionNodeTest,
      kAnyNodeTest,
      kNameTest
    };

    // `data` is a name test's local name, or "*", or a processing
    // instruction test's target; `namespace_uri` is a name test's, null for
    // a name without a prefix.
    explicit NodeTest(
        Kind kind,
        std::u16string data = std::u16string(),
        std::optional<std::u16string> namespace_uri = std::nullopt);
    NodeTest(const NodeTest&) = delete;
    NodeTest& operator=(const NodeTest&) = delete;
    ~NodeTest();

    void Trace(cppgc::Visitor* visitor) const;

    Kind GetKind() const { return kind_; }
    const std::u16string& Data() const { return data_; }
    const std::optional<std::u16string>& NamespaceURI() const {
      return namespace_uri_;
    }
    // The predicates that run while the axis is walked, which Optimize()
    // moves here where it can.
    HeapVector<Predicate>& MergedPredicates() { return merged_predicates_; }
    const HeapVector<Predicate>& MergedPredicates() const {
      return merged_predicates_;
    }

    // Takes the kind, data and namespace of `other`, keeping this test's
    // merged predicates.
    void AssignTest(const NodeTest& other);

   private:
    Kind kind_;
    std::u16string data_;
    std::optional<std::u16string> namespace_uri_;
    HeapVector<Predicate> merged_predicates_;
  };

  // Takes the predicates out of `predicates`, which may be null.
  Step(Axis axis, NodeTest* node_test, HeapVector<Predicate>* predicates);
  Step(const Step&) = delete;
  Step& operator=(const Step&) = delete;
  ~Step() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // Moves predicates into the node test where that gives the same result.
  void Optimize();

  // The nodes of the axis from `context` that pass the test and predicates,
  // into `nodes`, which is empty.
  void Evaluate(EvaluationContext& evaluation_context,
                Node* context,
                NodeSet& nodes) const;

  Axis GetAxis() const { return axis_; }
  const NodeTest& GetNodeTest() const { return *node_test_; }

 private:
  friend bool OptimizeStepPair(Step* first, Step* second);

  bool PredicatesAreContextListInsensitive() const;
  NodeTest& GetNodeTest() { return *node_test_; }
  void NodesInAxis(EvaluationContext& evaluation_context,
                   Node* context,
                   NodeSet& nodes) const;

  Axis axis_;
  cppgc::Member<NodeTest> node_test_;
  HeapVector<Predicate> predicates_;
};

// Makes "//" followed by a child step one descendant step in `first`, when
// that gives the same result, and returns whether it did.
bool OptimizeStepPair(Step* first, Step* second);

}  // namespace xpath
}  // namespace mitto

#endif  // MITTO_DOM_XPATH_STEP_H_
