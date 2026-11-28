// The DOM's XPathExpression: an expression parsed once, which evaluate() runs
// from a node, as Blink's XPathExpression does.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_expression.h
// Upstream: third_party/blink/renderer/core/xml/xpath_expression.cc

#ifndef MITTO_DOM_XPATH_EXPRESSION_H_
#define MITTO_DOM_XPATH_EXPRESSION_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}

class Node;
class XPathResult;

namespace xpath {
class Expression;
}

class XPathExpression final : public bindings::ScriptWrappable {
 public:
  // The expression that `expression` is, with its prefixes resolved through
  // `resolver`, or null after Blink's error.
  static XPathExpression* CreateExpression(
      const std::u16string& expression,
      v8::Local<v8::Object> resolver,
      bindings::ExceptionState& exception_state);

  explicit XPathExpression(xpath::Expression* top_expression);
  ~XPathExpression() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The member of the interface. `in_result` is never used, as in Blink.
  XPathResult* Evaluate(Node* context_node,
                        uint16_t type,
                        v8::Local<v8::Object> in_result,
                        bindings::ExceptionState& exception_state);

 private:
  cppgc::Member<xpath::Expression> top_expression_;
};

}  // namespace mitto

#endif  // MITTO_DOM_XPATH_EXPRESSION_H_
