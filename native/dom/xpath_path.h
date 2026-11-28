// XPath's location paths, filter expressions and the paths that follow them,
// as Blink's xpath_path.h evaluates them.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_path.h
// Upstream: third_party/blink/renderer/core/xml/xpath_path.cc

#ifndef MITTO_DOM_XPATH_PATH_H_
#define MITTO_DOM_XPATH_PATH_H_

#include "mitto/dom/heap_vector.h"
#include "mitto/dom/xpath_expression_node.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto::xpath {

class NodeSet;
class Predicate;
class Step;

class Filter final : public Expression {
 public:
  // Takes the predicates out of `predicates`.
  Filter(Expression* expression, HeapVector<Predicate>& predicates);
  ~Filter() override;

  void Trace(cppgc::Visitor* visitor) const override;
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;

 private:
  cppgc::Member<Expression> expression_;
  HeapVector<Predicate> predicates_;
};

class LocationPath final : public Expression {
 public:
  LocationPath();
  ~LocationPath() override;

  void Trace(cppgc::Visitor* visitor) const override;
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;

  void SetAbsolute(bool value) {
    absolute_ = value;
    SetIsContextNodeSensitive(!absolute_);
  }
  // Runs each step from the nodes of `nodes`, which then holds the result.
  void Evaluate(EvaluationContext& context, NodeSet& nodes) const;
  void AppendStep(Step* step);
  void InsertFirstStep(Step* step);

 private:
  HeapVector<Step> steps_;
  bool absolute_ = false;
};

class Path final : public Expression {
 public:
  Path(Expression* filter, LocationPath* path);
  ~Path() override;

  void Trace(cppgc::Visitor* visitor) const override;
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;

 private:
  cppgc::Member<Expression> filter_;
  cppgc::Member<LocationPath> path_;
};

}  // namespace mitto::xpath

#endif  // MITTO_DOM_XPATH_PATH_H_
