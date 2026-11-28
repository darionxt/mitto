// Copyright 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
// IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
// OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
// IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
// INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
// NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/xpath_predicate.h"

#include <cmath>
#include <utility>

#include "base/notreached.h"
#include "mitto/dom/node.h"
#include "mitto/dom/xpath_node_set.h"
#include "mitto/dom/xpath_util.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_set.h"

namespace mitto::xpath {

Number::Number(double value) : value_(value) {}

Number::~Number() = default;

void Number::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(value_);
  Expression::Trace(visitor);
}

Value Number::Evaluate(EvaluationContext&) const {
  return value_;
}

StringExpression::StringExpression(std::u16string value)
    : value_(std::move(value)) {}

StringExpression::~StringExpression() = default;

void StringExpression::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(value_);
  Expression::Trace(visitor);
}

Value StringExpression::Evaluate(EvaluationContext&) const {
  return value_;
}

Value Negative::Evaluate(EvaluationContext& context) const {
  const Value operand(SubExpr(0)->Evaluate(context));
  return -operand.ToNumber();
}

NumericOp::NumericOp(Opcode opcode, Expression* lhs, Expression* rhs)
    : opcode_(opcode) {
  AddSubExpression(lhs);
  AddSubExpression(rhs);
}

Value NumericOp::Evaluate(EvaluationContext& context) const {
  EvaluationContext cloned_context(context);
  const Value lhs(SubExpr(0)->Evaluate(context));
  const Value rhs(SubExpr(1)->Evaluate(cloned_context));
  const double left = lhs.ToNumber();
  const double right = rhs.ToNumber();
  switch (opcode_) {
    case kOpAdd:
      return left + right;
    case kOpSub:
      return left - right;
    case kOpMul:
      return left * right;
    case kOpDiv:
      return left / right;
    case kOpMod:
      return std::fmod(left, right);
  }
  NOTREACHED();
}

EqTestOp::EqTestOp(Opcode opcode, Expression* lhs, Expression* rhs)
    : opcode_(opcode) {
  AddSubExpression(lhs);
  AddSubExpression(rhs);
}

bool EqTestOp::Compare(EvaluationContext& context,
                       const Value& lhs,
                       const Value& rhs) const {
  if (lhs.IsNodeSet()) {
    const NodeSet& lhs_set = lhs.ToNodeSet(&context);
    if (rhs.IsNodeSet()) {
      // True if a node of each set gives true on their string values.
      const NodeSet& rhs_set = rhs.ToNodeSet(&context);
      for (size_t i = 0; i < lhs_set.size(); ++i) {
        for (size_t j = 0; j < rhs_set.size(); ++j) {
          if (Compare(context, StringValue(lhs_set[i]),
                      StringValue(rhs_set[j]))) {
            return true;
          }
        }
      }
      return false;
    }
    if (rhs.IsNumber()) {
      // True if a node's string value, as a number, gives true.
      for (size_t i = 0; i < lhs_set.size(); ++i) {
        if (Compare(context, Value(StringValue(lhs_set[i])).ToNumber(), rhs)) {
          return true;
        }
      }
      return false;
    }
    if (rhs.IsString()) {
      // True if a node's string value gives true.
      for (size_t i = 0; i < lhs_set.size(); ++i) {
        if (Compare(context, StringValue(lhs_set[i]), rhs)) {
          return true;
        }
      }
      return false;
    }
    if (rhs.IsBoolean()) {
      // The set as a boolean.
      return Compare(context, lhs.ToBoolean(), rhs);
    }
    NOTREACHED();
  }
  if (rhs.IsNodeSet()) {
    const NodeSet& rhs_set = rhs.ToNodeSet(&context);
    if (lhs.IsNumber()) {
      for (size_t i = 0; i < rhs_set.size(); ++i) {
        if (Compare(context, lhs, Value(StringValue(rhs_set[i])).ToNumber())) {
          return true;
        }
      }
      return false;
    }
    if (lhs.IsString()) {
      for (size_t i = 0; i < rhs_set.size(); ++i) {
        if (Compare(context, lhs, StringValue(rhs_set[i]))) {
          return true;
        }
      }
      return false;
    }
    if (lhs.IsBoolean()) {
      return Compare(context, lhs, rhs.ToBoolean());
    }
    NOTREACHED();
  }

  // Neither side is a node-set.
  switch (opcode_) {
    case kOpcodeEqual:
    case kOpcodeNotEqual: {
      bool equal;
      if (lhs.IsBoolean() || rhs.IsBoolean()) {
        equal = lhs.ToBoolean() == rhs.ToBoolean();
      } else if (lhs.IsNumber() || rhs.IsNumber()) {
        equal = lhs.ToNumber() == rhs.ToNumber();
      } else {
        equal = lhs.ToString() == rhs.ToString();
      }
      return opcode_ == kOpcodeEqual ? equal : !equal;
    }
    case kOpcodeGreaterThan:
      return lhs.ToNumber() > rhs.ToNumber();
    case kOpcodeGreaterOrEqual:
      return lhs.ToNumber() >= rhs.ToNumber();
    case kOpcodeLessThan:
      return lhs.ToNumber() < rhs.ToNumber();
    case kOpcodeLessOrEqual:
      return lhs.ToNumber() <= rhs.ToNumber();
  }
  NOTREACHED();
}

Value EqTestOp::Evaluate(EvaluationContext& context) const {
  EvaluationContext cloned_context(context);
  const Value lhs(SubExpr(0)->Evaluate(context));
  const Value rhs(SubExpr(1)->Evaluate(cloned_context));
  return Compare(context, lhs, rhs);
}

LogicalOp::LogicalOp(Opcode opcode, Expression* lhs, Expression* rhs)
    : opcode_(opcode) {
  AddSubExpression(lhs);
  AddSubExpression(rhs);
}

Value LogicalOp::Evaluate(EvaluationContext& context) const {
  EvaluationContext cloned_context(context);
  const Value lhs(SubExpr(0)->Evaluate(context));
  // XPath evaluates the right side only if the left does not decide.
  const bool lhs_bool = lhs.ToBoolean();
  const bool short_circuit_on = opcode_ != kOpAnd;
  if (lhs_bool == short_circuit_on) {
    return lhs_bool;
  }
  return SubExpr(1)->Evaluate(cloned_context).ToBoolean();
}

Value Union::Evaluate(EvaluationContext& context) const {
  // The left side may change the context's node, and the right starts from
  // the one before it.
  EvaluationContext cloned_context = context;
  Value lhs_result = SubExpr(0)->Evaluate(context);
  const Value rhs = SubExpr(1)->Evaluate(cloned_context);

  NodeSet& result_set = lhs_result.ModifiableNodeSet(context);
  const NodeSet& rhs_nodes = rhs.ToNodeSet(&cloned_context);

  // Both sets hold every node here, so the collector keeps them.
  absl::flat_hash_set<Node*> nodes;
  for (size_t i = 0; i < result_set.size(); ++i) {
    nodes.insert(result_set[i]);
  }
  for (size_t i = 0; i < rhs_nodes.size(); ++i) {
    if (nodes.insert(rhs_nodes[i]).second) {
      result_set.Append(rhs_nodes[i]);
    }
  }
  // Not sorted, since an order is not always needed.
  result_set.MarkSorted(false);
  return lhs_result;
}

Predicate::Predicate(Expression* expression) : expression_(expression) {}

void Predicate::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(expression_);
}

bool Predicate::Evaluate(EvaluationContext& context) const {
  // A copy, since position() reads the context's node as it is.
  EvaluationContext cloned_context = context;
  const Value result(expression_->Evaluate(cloned_context));
  if (result.IsNumber()) {
    // Blink compares position() with the number through an EqTestOp.
    return static_cast<double>(context.position) == result.ToNumber();
  }
  return result.ToBoolean();
}

Value::Type Number::ResultType() const {
  return Value::kNumberValue;
}

Value::Type StringExpression::ResultType() const {
  return Value::kStringValue;
}

Value::Type Negative::ResultType() const {
  return Value::kNumberValue;
}

Value::Type NumericOp::ResultType() const {
  return Value::kNumberValue;
}

Value::Type EqTestOp::ResultType() const {
  return Value::kBooleanValue;
}

Value::Type LogicalOp::ResultType() const {
  return Value::kBooleanValue;
}

Value::Type Union::ResultType() const {
  return Value::kNodeSetValue;
}

}  // namespace mitto::xpath
