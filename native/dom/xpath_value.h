// A value of XPath: a node-set, a boolean, a number or a string, and the
// conversions between them, as Blink's xpath::Value has them.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_value.h
// Upstream: third_party/blink/renderer/core/xml/xpath_value.cc

#ifndef MITTO_DOM_XPATH_VALUE_H_
#define MITTO_DOM_XPATH_VALUE_H_

#include <optional>
#include <string>
#include <string_view>

#include "mitto/dom/xpath_node_set.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Node;

namespace xpath {

struct EvaluationContext;

// What a node-set or string value holds, on the heap so that a value can be
// copied cheaply.
class ValueData final : public cppgc::GarbageCollected<ValueData> {
 public:
  ValueData();
  explicit ValueData(const NodeSet& node_set);
  explicit ValueData(NodeSet* node_set);
  explicit ValueData(std::u16string string);
  ValueData(const ValueData&) = delete;
  ValueData& operator=(const ValueData&) = delete;
  ~ValueData();

  void Trace(cppgc::Visitor* visitor) const;

  NodeSet& GetNodeSet() { return *node_set_; }
  const std::u16string& string() const { return string_; }

 private:
  std::u16string string_;
  cppgc::Member<NodeSet> node_set_;
};

class Value {
 public:
  enum Type { kNodeSetValue, kBooleanValue, kNumberValue, kStringValue };

  struct AdoptTag {};

  // Implicit, as Blink's, so that an expression returns a number, a boolean,
  // a string or a node-set as its value.
  Value(double value);
  Value(bool value);
  Value(std::u16string value);
  Value(const NodeSet& value);
  // A node-set of one node.
  Value(Node* value);
  // A node-set that is `value` itself, not a copy.
  Value(NodeSet* value, AdoptTag);
  // No other type converts to a value, so that an integer or a pointer does
  // not become a boolean by accident.
  template <typename T>
  Value(T) = delete;

  Value(const Value& other);
  Value& operator=(const Value& other);
  ~Value();

  void Trace(cppgc::Visitor* visitor) const;

  Type GetType() const { return type_; }
  bool IsNodeSet() const { return type_ == kNodeSetValue; }
  bool IsBoolean() const { return type_ == kBooleanValue; }
  bool IsNumber() const { return type_ == kNumberValue; }
  bool IsString() const { return type_ == kStringValue; }

  // The node-set, or an empty one for a value of another type, which counts
  // as a failed conversion in `context` if there is one.
  const NodeSet& ToNodeSet(EvaluationContext* context) const;
  // The node-set to change, which the value becomes, as above.
  NodeSet& ModifiableNodeSet(EvaluationContext& context);
  bool ToBoolean() const;
  double ToNumber() const;
  std::u16string ToString() const;

 private:
  Type type_;
  bool bool_ = false;
  double number_ = 0;
  mutable cppgc::Member<ValueData> data_;
};

// WTF's StringToDouble(): the whole of `text`, after ASCII spaces, as a
// number, or nothing.
std::optional<double> StringToDouble(std::u16string_view text);

}  // namespace xpath
}  // namespace mitto

#endif  // MITTO_DOM_XPATH_VALUE_H_
