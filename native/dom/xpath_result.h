// The DOM's XPathResult, as Blink's keeps one: a number, string or boolean,
// or a node-set that a page reads as an iterator, which a change to the
// document's tree invalidates, as a snapshot, or as a single node.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_result.h
// Upstream: third_party/blink/renderer/core/xml/xpath_result.cc

#ifndef MITTO_DOM_XPATH_RESULT_H_
#define MITTO_DOM_XPATH_RESULT_H_

#include <stddef.h>
#include <stdint.h>

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/xpath_value.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}

class Document;
class Node;

namespace xpath {
class NodeSet;
struct EvaluationContext;
}  // namespace xpath

class XPathResult final : public bindings::ScriptWrappable {
 public:
  // The interface's constants.
  enum Type : uint16_t {
    kAnyType = 0,
    kNumberType = 1,
    kStringType = 2,
    kBooleanType = 3,
    kUnorderedNodeIteratorType = 4,
    kOrderedNodeIteratorType = 5,
    kUnorderedNodeSnapshotType = 6,
    kOrderedNodeSnapshotType = 7,
    kAnyUnorderedNodeType = 8,
    kFirstOrderedNodeType = 9,
  };

  // The result of `value`, which an expression gave in `context`: of its
  // type, and an unordered iterator for a node-set.
  XPathResult(xpath::EvaluationContext& context, const xpath::Value& value);
  ~XPathResult() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // Converts the result to `type`, or throws Blink's TypeError if a value
  // that is not a node-set would have to become one.
  void ConvertTo(uint16_t type, bindings::ExceptionState& exception_state);

  // The members of the interface.
  uint16_t ResultType() const { return result_type_; }
  double NumberValue(bindings::ExceptionState& exception_state) const;
  std::u16string StringValue(bindings::ExceptionState& exception_state) const;
  bool BooleanValue(bindings::ExceptionState& exception_state) const;
  Node* SingleNodeValue(bindings::ExceptionState& exception_state) const;
  bool InvalidIteratorState() const;
  uint32_t SnapshotLength(bindings::ExceptionState& exception_state) const;
  Node* IterateNext(bindings::ExceptionState& exception_state);
  Node* SnapshotItem(uint32_t index, bindings::ExceptionState& exception_state);

 private:
  xpath::NodeSet& GetNodeSet() { return *node_set_; }

  xpath::Value value_;
  size_t node_set_position_ = 0;
  // The iterator's copy of a node-set, which the value keeps for the other
  // types.
  cppgc::Member<xpath::NodeSet> node_set_;
  cppgc::Member<Document> document_;
  uint64_t dom_tree_version_ = 0;
  uint16_t result_type_;
};

}  // namespace mitto

#endif  // MITTO_DOM_XPATH_RESULT_H_
