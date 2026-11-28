#include "mitto/dom/xpath_evaluator.h"

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_xpath_evaluator.h"
#include "mitto/dom/document.h"
#include "mitto/dom/node.h"
#include "mitto/dom/xpath_expression.h"
#include "mitto/dom/xpath_result.h"
#include "mitto/dom/xpath_util.h"

namespace mitto {

// static
XPathEvaluator* XPathEvaluator::Create() {
  return bindings::MakeGarbageCollected<XPathEvaluator>();
}

XPathEvaluator::XPathEvaluator() = default;

XPathEvaluator::~XPathEvaluator() = default;

const bindings::WrapperTypeInfo* XPathEvaluator::GetWrapperTypeInfo() const {
  return &bindings::V8XPathEvaluator::kWrapperTypeInfo;
}

XPathExpression* XPathEvaluator::CreateExpression(
    const std::u16string& expression,
    v8::Local<v8::Object> resolver,
    bindings::ExceptionState& exception_state) {
  return XPathExpression::CreateExpression(expression, resolver,
                                           exception_state);
}

Node* XPathEvaluator::CreateNSResolver(Node* node_resolver) {
  // The DOM standard's createNSResolver() gives the node itself.
  return node_resolver;
}

XPathResult* XPathEvaluator::Evaluate(
    const std::u16string& expression,
    Node* context_node,
    v8::Local<v8::Object> resolver,
    uint16_t type,
    v8::Local<v8::Object> in_result,
    bindings::ExceptionState& exception_state) {
  // The node is checked before the expression is parsed.
  if (!xpath::IsValidContextNode(context_node)) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        base::StrCat({"The node provided is '",
                      base::UTF16ToUTF8(context_node->NodeName()),
                      "', which is not a valid context node type."}));
    return nullptr;
  }
  XPathExpression* const parsed =
      CreateExpression(expression, resolver, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  return parsed->Evaluate(context_node, type, v8::Local<v8::Object>(),
                          exception_state);
}

// Document's members, which Blink's DocumentXPathEvaluator gives through an
// XPathEvaluator that it keeps for the document, which nothing can see.

XPathExpression* Document::CreateExpression(
    const std::u16string& expression,
    v8::Local<v8::Object> resolver,
    bindings::ExceptionState& exception_state) {
  return XPathEvaluator::Create()->CreateExpression(expression, resolver,
                                                    exception_state);
}

Node* Document::CreateNSResolver(Node* node_resolver) {
  return XPathEvaluator::Create()->CreateNSResolver(node_resolver);
}

XPathResult* Document::Evaluate(const std::u16string& expression,
                                Node* context_node,
                                v8::Local<v8::Object> resolver,
                                uint16_t type,
                                v8::Local<v8::Object> in_result,
                                bindings::ExceptionState& exception_state) {
  return XPathEvaluator::Create()->Evaluate(expression, context_node, resolver,
                                            type, in_result, exception_state);
}

}  // namespace mitto
