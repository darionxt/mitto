#include "mitto/dom/xpath_variable_reference.h"

#include <string>

namespace mitto::xpath {

Value VariableReference::Evaluate(EvaluationContext&) const {
  return std::u16string();
}

Value::Type VariableReference::ResultType() const {
  return Value::kStringValue;
}

}  // namespace mitto::xpath
