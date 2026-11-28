#include "mitto/dom/xpath_expression.h"

#include <string>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_xpath_expression.h"
#include "mitto/dom/node.h"
#include "mitto/dom/xpath_expression_node.h"
#include "mitto/dom/xpath_parser.h"
#include "mitto/dom/xpath_result.h"
#include "mitto/dom/xpath_util.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// static
XPathExpression* XPathExpression::CreateExpression(
    const std::u16string& expression,
    v8::Local<v8::Object> resolver,
    bindings::ExceptionState& exception_state) {
  xpath::Parser parser(exception_state.GetIsolate());
  xpath::Expression* const top_expression =
      parser.ParseStatement(expression, resolver, exception_state);
  if (!top_expression) {
    return nullptr;
  }
  return bindings::MakeGarbageCollected<XPathExpression>(top_expression);
}

XPathExpression::XPathExpression(xpath::Expression* top_expression)
    : top_expression_(top_expression) {}

XPathExpression::~XPathExpression() = default;

const bindings::WrapperTypeInfo* XPathExpression::GetWrapperTypeInfo() const {
  return &bindings::V8XPathExpression::kWrapperTypeInfo;
}

void XPathExpression::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(top_expression_);
}

XPathResult* XPathExpression::Evaluate(
    Node* context_node,
    uint16_t type,
    v8::Local<v8::Object> in_result,
    bindings::ExceptionState& exception_state) {
  if (!xpath::IsValidContextNode(context_node)) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        base::StrCat({"The node provided is '",
                      base::UTF16ToUTF8(context_node->NodeName()),
                      "', which is not a valid context node type."}));
    return nullptr;
  }

  bool had_type_conversion_error = false;
  xpath::EvaluationContext evaluation_context(*context_node,
                                              had_type_conversion_error);
  XPathResult* const result = bindings::MakeGarbageCollected<XPathResult>(
      evaluation_context, top_expression_->Evaluate(evaluation_context));
  if (had_type_conversion_error) {
    // XPath does not say what a failed conversion does.
    exception_state.ThrowDOMException(
        "SyntaxError",
        "Type conversion failed while evaluating the expression.");
    return nullptr;
  }
  if (type != XPathResult::kAnyType) {
    result->ConvertTo(type, exception_state);
    if (exception_state.HadException()) {
      return nullptr;
    }
  }
  return result;
}

}  // namespace mitto
