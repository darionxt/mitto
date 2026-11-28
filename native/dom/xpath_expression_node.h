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
