// XPath's literals, operators and predicates, as Blink's xpath_predicate.h
// evaluates them.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_predicate.h
// Upstream: third_party/blink/renderer/core/xml/xpath_predicate.cc

#ifndef MITTO_DOM_XPATH_PREDICATE_H_
#define MITTO_DOM_XPATH_PREDICATE_H_

#include <string>

#include "mitto/dom/xpath_expression_node.h"
#include "mitto/dom/xpath_value.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto::xpath {

class Number final : public Expression {
 public:
  explicit Number(double value);
  ~Number() override;

  void Trace(cppgc::Visitor* visitor) const override;
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;

 private:
  Value value_;
};

class StringExpression final : public Expression {
 public:
  explicit StringExpression(std::u16string value);
  ~StringExpression() override;

  void Trace(cppgc::Visitor* visitor) const override;
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;

 private:
  Value value_;
};

class Negative final : public Expression {
 public:
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;
};

class NumericOp final : public Expression {
 public:
  enum Opcode { kOpAdd, kOpSub, kOpMul, kOpDiv, kOpMod };

  NumericOp(Opcode opcode, Expression* lhs, Expression* rhs);

  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;

 private:
  const Opcode opcode_;
};

class EqTestOp final : public Expression {
 public:
  enum Opcode {
    kOpcodeEqual,
    kOpcodeNotEqual,
    kOpcodeGreaterThan,
    kOpcodeLessThan,
    kOpcodeGreaterOrEqual,
    kOpcodeLessOrEqual
  };

  EqTestOp(Opcode opcode, Expression* lhs, Expression* rhs);

  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;

 private:
  bool Compare(EvaluationContext& context,
               const Value& lhs,
               const Value& rhs) const;

  const Opcode opcode_;
};

class LogicalOp final : public Expression {
 public:
  enum Opcode { kOpAnd, kOpOr };

  LogicalOp(Opcode opcode, Expression* lhs, Expression* rhs);

  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;

 private:
  const Opcode opcode_;
};

class Union final : public Expression {
 public:
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;
};

class Predicate final : public cppgc::GarbageCollected<Predicate> {
 public:
  explicit Predicate(Expression* expression);
  Predicate(const Predicate&) = delete;
  Predicate& operator=(const Predicate&) = delete;

  void Trace(cppgc::Visitor* visitor) const;

  // Whether the node of `context` passes: a number is a position, as
  // "foo[3]" means "foo[position()=3]".
  bool Evaluate(EvaluationContext& context) const;
  bool IsContextPositionSensitive() const {
    return expression_->IsContextPositionSensitive() ||
           expression_->ResultType() == Value::kNumberValue;
  }
  bool IsContextSizeSensitive() const {
    return expression_->IsContextSizeSensitive();
  }

 private:
  cppgc::Member<Expression> expression_;
};

}  // namespace mitto::xpath

#endif  // MITTO_DOM_XPATH_PREDICATE_H_
