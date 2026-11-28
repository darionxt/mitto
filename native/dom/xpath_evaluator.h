// The DOM's XPathEvaluator, whose members Document has too, as Blink's
// XPathEvaluator and DocumentXPathEvaluator give them.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_evaluator.h
// Upstream: third_party/blink/renderer/core/xml/xpath_evaluator.cc
// Upstream: third_party/blink/renderer/core/xml/document_xpath_evaluator.cc

#ifndef MITTO_DOM_XPATH_EVALUATOR_H_
#define MITTO_DOM_XPATH_EVALUATOR_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}

class Node;
class XPathExpression;
class XPathResult;

class XPathEvaluator final : public bindings::ScriptWrappable {
 public:
  static XPathEvaluator* Create();

  XPathEvaluator();
  ~XPathEvaluator() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface. A resolver is a page's XPathNSResolver,
  // empty for null, and `in_result` is never used, as in Blink.
  XPathExpression* CreateExpression(const std::u16string& expression,
                                    v8::Local<v8::Object> resolver,
                                    bindings::ExceptionState& exception_state);
  Node* CreateNSResolver(Node* node_resolver);
  XPathResult* Evaluate(const std::u16string& expression,
                        Node* context_node,
                        v8::Local<v8::Object> resolver,
                        uint16_t type,
                        v8::Local<v8::Object> in_result,
                        bindings::ExceptionState& exception_state);
};

}  // namespace mitto

#endif  // MITTO_DOM_XPATH_EVALUATOR_H_
