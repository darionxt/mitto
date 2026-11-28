#include "mitto/dom/xpath_expression_node.h"

#include "mitto/dom/node.h"

namespace mitto::xpath {

EvaluationContext::EvaluationContext(Node& context_node,
                                     bool& had_type_conversion_error)
    : node(&context_node),
      size(1),
      position(1),
      had_type_conversion_error(had_type_conversion_error) {}

Expression::Expression() = default;

Expression::~Expression() = default;

void Expression::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(sub_expressions_);
  ParseNode::Trace(visitor);
}

void Expression::AddSubExpression(Expression* expression) {
  is_context_node_sensitive_ |= expression->is_context_node_sensitive_;
  is_context_position_sensitive_ |= expression->is_context_position_sensitive_;
  is_context_size_sensitive_ |= expression->is_context_size_sensitive_;
  sub_expressions_.push_back(expression);
}

}  // namespace mitto::xpath
