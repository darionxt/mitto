// Copyright (C) 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006, 2009 Apple Inc.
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

#include "mitto/dom/xpath_path.h"

#include <vector>

#include "mitto/dom/node.h"
#include "mitto/dom/xpath_node_set.h"
#include "mitto/dom/xpath_predicate.h"
#include "mitto/dom/xpath_step.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"

namespace mitto::xpath {

Filter::Filter(Expression* expression, HeapVector<Predicate>& predicates)
    : expression_(expression) {
  for (Predicate* const predicate : predicates.ToVector()) {
    predicates_.push_back(predicate);
  }
  predicates.clear();
  SetIsContextNodeSensitive(expression_->IsContextNodeSensitive());
  SetIsContextPositionSensitive(expression_->IsContextPositionSensitive());
  SetIsContextSizeSensitive(expression_->IsContextSizeSensitive());
}

Filter::~Filter() = default;

void Filter::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(expression_);
  visitor->Trace(predicates_);
  Expression::Trace(visitor);
}

Value Filter::Evaluate(EvaluationContext& evaluation_context) const {
  Value value = expression_->Evaluate(evaluation_context);
  NodeSet& nodes = value.ModifiableNodeSet(evaluation_context);
  nodes.Sort();
  for (size_t i = 0; i < predicates_.size(); ++i) {
    NodeSet* const new_nodes = NodeSet::Create();
    evaluation_context.size = nodes.size();
    evaluation_context.position = 0;
    for (size_t j = 0; j < nodes.size(); ++j) {
      Node* const node = nodes[j];
      evaluation_context.node = node;
      ++evaluation_context.position;
      if (predicates_[i]->Evaluate(evaluation_context)) {
        new_nodes->Append(node);
      }
    }
    nodes.Swap(*new_nodes);
  }
  return value;
}

LocationPath::LocationPath() {
  SetIsContextNodeSensitive(true);
}

LocationPath::~LocationPath() = default;

void LocationPath::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(steps_);
  Expression::Trace(visitor);
}

Value LocationPath::Evaluate(EvaluationContext& evaluation_context) const {
  EvaluationContext cloned_context = evaluation_context;
  // "/" is the document of a node in one, and otherwise the top of the tree
  // that holds it, which XPath leaves open and Blink takes for Firefox's
  // sake: an attribute is its own top. Blink takes the owner document of a
  // connected node outside a shadow tree and the highest ancestor of any
  // other, which is each node's tree root.
  Node* context = evaluation_context.node;
  if (absolute_ && context->GetNodeType() != Node::kDocumentNode) {
    context = &context->TreeRoot();
  }
  NodeSet* const nodes = NodeSet::Create();
  nodes->Append(context);
  Evaluate(cloned_context, *nodes);
  return Value(nodes, Value::AdoptTag());
}

void LocationPath::Evaluate(EvaluationContext& context, NodeSet& nodes) const {
  bool result_is_sorted = nodes.IsSorted();
  for (size_t i = 0; i < steps_.size(); ++i) {
    Step* const step = steps_[i];
    NodeSet* const new_nodes = NodeSet::Create();
    // Every node is in a set here as well, so the collector keeps them.
    absl::flat_hash_set<Node*> new_nodes_set;

    const Step::Axis axis = step->GetAxis();
    const bool need_to_check_for_duplicate_nodes =
        !nodes.SubtreesAreDisjoint() ||
        (axis != Step::kChildAxis && axis != Step::kSelfAxis &&
         axis != Step::kDescendantAxis && axis != Step::kDescendantOrSelfAxis &&
         axis != Step::kAttributeAxis);
    if (need_to_check_for_duplicate_nodes) {
      result_is_sorted = false;
    }
    // A simple check, which could cover more cases.
    if (nodes.SubtreesAreDisjoint() &&
        (axis == Step::kChildAxis || axis == Step::kSelfAxis)) {
      new_nodes->MarkSubtreesDisjoint(true);
    }

    for (size_t j = 0; j < nodes.size(); ++j) {
      NodeSet* const matches = NodeSet::Create();
      step->Evaluate(context, nodes[j], *matches);
      if (!matches->IsSorted()) {
        result_is_sorted = false;
      }
      for (size_t k = 0; k < matches->size(); ++k) {
        Node* const node = (*matches)[k];
        if (!need_to_check_for_duplicate_nodes ||
            new_nodes_set.insert(node).second) {
          new_nodes->Append(node);
        }
      }
    }
    nodes.Swap(*new_nodes);
  }
  nodes.MarkSorted(result_is_sorted);
}

void LocationPath::AppendStep(Step* step) {
  const size_t step_count = steps_.size();
  if (step_count && OptimizeStepPair(steps_[step_count - 1], step)) {
    return;
  }
  step->Optimize();
  steps_.push_back(step);
}

void LocationPath::InsertFirstStep(Step* step) {
  if (!steps_.empty() && OptimizeStepPair(step, steps_[0])) {
    steps_.set(0, step);
    return;
  }
  step->Optimize();
  steps_.insert(0, step);
}

Path::Path(Expression* filter, LocationPath* path)
    : filter_(filter), path_(path) {
  SetIsContextNodeSensitive(filter->IsContextNodeSensitive());
  SetIsContextPositionSensitive(filter->IsContextPositionSensitive());
  SetIsContextSizeSensitive(filter->IsContextSizeSensitive());
}

Path::~Path() = default;

void Path::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(filter_);
  visitor->Trace(path_);
  Expression::Trace(visitor);
}

Value Path::Evaluate(EvaluationContext& context) const {
  Value value = filter_->Evaluate(context);
  NodeSet& nodes = value.ModifiableNodeSet(context);
  path_->Evaluate(context, nodes);
  return value;
}

Value::Type Filter::ResultType() const {
  return Value::kNodeSetValue;
}

Value::Type LocationPath::ResultType() const {
  return Value::kNodeSetValue;
}

Value::Type Path::ResultType() const {
  return Value::kNodeSetValue;
}

}  // namespace mitto::xpath
