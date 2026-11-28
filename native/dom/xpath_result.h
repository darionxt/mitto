// Copyright (C) 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006, 2009 Apple Inc. All rights reserved.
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
