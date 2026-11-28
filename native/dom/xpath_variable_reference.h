// An XPath variable reference, such as "$name". The DOM's methods bind no
// variables, so each gives the empty string, as Blink's VariableReference
// gives it for a name that it finds no binding of.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_variable_reference.h
// Upstream: third_party/blink/renderer/core/xml/xpath_variable_reference.cc

#ifndef MITTO_DOM_XPATH_VARIABLE_REFERENCE_H_
#define MITTO_DOM_XPATH_VARIABLE_REFERENCE_H_

#include "mitto/dom/xpath_expression_node.h"

namespace mitto::xpath {

class VariableReference final : public Expression {
 public:
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;
};

}  // namespace mitto::xpath

#endif  // MITTO_DOM_XPATH_VARIABLE_REFERENCE_H_
