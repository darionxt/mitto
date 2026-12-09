// Copyright (C) 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006, 2009 Apple Inc.
// Copyright 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006 Apple Computer, Inc.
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
// The nodes of a parsed XPath expression and what they evaluate in, as
// Blink's xpath_expression_node.h has them.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_expression_node.h
// Upstream: third_party/blink/renderer/core/xml/xpath_expression_node.cc

#ifndef MITTO_DOM_XPATH_EXPRESSION_NODE_H_
#define MITTO_DOM_XPATH_EXPRESSION_NODE_H_

#include <stddef.h>

#include "base/memory/raw_ptr_exclusion.h"
#include "base/memory/raw_ref.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/xpath_value.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Node;

namespace xpath {

class IdIndex;

// The context of an evaluation: its node, position and size. A copy shares
// the flag of a failed conversion. Lives on the stack. A page's expressions
// have no variables, so it binds none, as Blink's binds none for the DOM's
// methods.
struct EvaluationContext {
  EvaluationContext(Node& context_node, bool& had_type_conversion_error);

  // On the stack only, as the garbage collector scans it.
  RAW_PTR_EXCLUSION Node* node;
  size_t size;
  size_t position;
  raw_ref<bool> had_type_conversion_error;
  // The IDs that id() has looked up in this evaluation, or null for none to
  // keep.
  // RAW_PTR_EXCLUSION: on the stack of the evaluation, as it is.
  RAW_PTR_EXCLUSION IdIndex* id_index = nullptr;
};

class ParseNode : public cppgc::GarbageCollected<ParseNode> {
 public:
  virtual ~ParseNode() = default;
  virtual void Trace(cppgc::Visitor* visitor) const {}
};

class Expression : public ParseNode {
 public:
  Expression();
  Expression(const Expression&) = delete;
  Expression& operator=(const Expression&) = delete;
  ~Expression() override;

  void Trace(cppgc::Visitor* visitor) const override;

  virtual Value Evaluate(EvaluationContext& context) const = 0;
  virtual Value::Type ResultType() const = 0;

  void AddSubExpression(Expression* expression);

  bool IsContextNodeSensitive() const { return is_context_node_sensitive_; }
  bool IsContextPositionSensitive() const {
    return is_context_position_sensitive_;
  }
  bool IsContextSizeSensitive() const { return is_context_size_sensitive_; }
  void SetIsContextNodeSensitive(bool value) {
    is_context_node_sensitive_ = value;
  }
  void SetIsContextPositionSensitive(bool value) {
    is_context_position_sensitive_ = value;
  }
  void SetIsContextSizeSensitive(bool value) {
    is_context_size_sensitive_ = value;
  }

 protected:
  size_t SubExprCount() const { return sub_expressions_.size(); }
  Expression* SubExpr(size_t index) const { return sub_expressions_[index]; }

 private:
  HeapVector<Expression> sub_expressions_;
  bool is_context_node_sensitive_ = false;
  bool is_context_position_sensitive_ = false;
  bool is_context_size_sensitive_ = false;
};

}  // namespace xpath
}  // namespace mitto

#endif  // MITTO_DOM_XPATH_EXPRESSION_NODE_H_
