// Copyright (C) 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006, 2009 Apple Inc.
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
//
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
