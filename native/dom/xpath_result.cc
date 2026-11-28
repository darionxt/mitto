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

#include "mitto/dom/xpath_result.h"

#include "base/notreached.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_xpath_result.h"
#include "mitto/dom/document.h"
#include "mitto/dom/node.h"
#include "mitto/dom/xpath_expression_node.h"
#include "mitto/dom/xpath_node_set.h"

namespace mitto {

namespace {

constexpr char kNotNodeSet[] =
    "The result is not a node set, and therefore cannot be converted to the "
    "desired type.";

}  // namespace

XPathResult::XPathResult(xpath::EvaluationContext& context,
                         const xpath::Value& value)
    : value_(value) {
  switch (value_.GetType()) {
    case xpath::Value::kBooleanValue:
      result_type_ = kBooleanType;
      return;
    case xpath::Value::kNumberValue:
      result_type_ = kNumberType;
      return;
    case xpath::Value::kStringValue:
      result_type_ = kStringType;
      return;
    case xpath::Value::kNodeSetValue:
      result_type_ = kUnorderedNodeIteratorType;
      node_set_position_ = 0;
      node_set_ = xpath::NodeSet::Create(value_.ToNodeSet(&context));
      document_ = &context.node->GetDocument();
      dom_tree_version_ = document_->DomTreeVersion();
      return;
  }
  NOTREACHED();
}

XPathResult::~XPathResult() = default;

const bindings::WrapperTypeInfo* XPathResult::GetWrapperTypeInfo() const {
  return &bindings::V8XPathResult::kWrapperTypeInfo;
}

void XPathResult::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(value_);
  visitor->Trace(node_set_);
  visitor->Trace(document_);
}

void XPathResult::ConvertTo(uint16_t type,
                            bindings::ExceptionState& exception_state) {
  switch (type) {
    case kAnyType:
      break;
    case kNumberType:
      result_type_ = kNumberType;
      value_ = value_.ToNumber();
      break;
    case kStringType:
      result_type_ = kStringType;
      value_ = value_.ToString();
      break;
    case kBooleanType:
      result_type_ = kBooleanType;
      value_ = value_.ToBoolean();
      break;
    case kUnorderedNodeIteratorType:
    case kUnorderedNodeSnapshotType:
    case kAnyUnorderedNodeType:
    // SingleNodeValue() sorts for the first ordered node.
    case kFirstOrderedNodeType:
      if (!value_.IsNodeSet()) {
        exception_state.ThrowTypeError(kNotNodeSet);
        return;
      }
      result_type_ = type;
      break;
    case kOrderedNodeIteratorType:
      if (!value_.IsNodeSet()) {
        exception_state.ThrowTypeError(kNotNodeSet);
        return;
      }
      GetNodeSet().Sort();
      result_type_ = type;
      break;
    case kOrderedNodeSnapshotType:
      if (!value_.IsNodeSet()) {
        exception_state.ThrowTypeError(kNotNodeSet);
        return;
      }
      value_.ToNodeSet(nullptr).Sort();
      result_type_ = type;
      break;
  }
  // Blink leaves the result as it is for a type that is none of these.
}

double XPathResult::NumberValue(
    bindings::ExceptionState& exception_state) const {
  if (ResultType() != kNumberType) {
    exception_state.ThrowTypeError("The result type is not a number.");
    return 0.0;
  }
  return value_.ToNumber();
}

std::u16string XPathResult::StringValue(
    bindings::ExceptionState& exception_state) const {
  if (ResultType() != kStringType) {
    exception_state.ThrowTypeError("The result type is not a string.");
    return std::u16string();
  }
  return value_.ToString();
}

bool XPathResult::BooleanValue(
    bindings::ExceptionState& exception_state) const {
  if (ResultType() != kBooleanType) {
    exception_state.ThrowTypeError("The result type is not a boolean.");
    return false;
  }
  return value_.ToBoolean();
}

Node* XPathResult::SingleNodeValue(
    bindings::ExceptionState& exception_state) const {
  if (ResultType() != kAnyUnorderedNodeType &&
      ResultType() != kFirstOrderedNodeType) {
    exception_state.ThrowTypeError("The result type is not a single node.");
    return nullptr;
  }
  const xpath::NodeSet& nodes = value_.ToNodeSet(nullptr);
  if (ResultType() == kFirstOrderedNodeType) {
    return nodes.FirstNode();
  }
  return nodes.AnyNode();
}

bool XPathResult::InvalidIteratorState() const {
  if (ResultType() != kUnorderedNodeIteratorType &&
      ResultType() != kOrderedNodeIteratorType) {
    return false;
  }
  return document_->DomTreeVersion() != dom_tree_version_;
}

uint32_t XPathResult::SnapshotLength(
    bindings::ExceptionState& exception_state) const {
  if (ResultType() != kUnorderedNodeSnapshotType &&
      ResultType() != kOrderedNodeSnapshotType) {
    exception_state.ThrowTypeError("The result type is not a snapshot.");
    return 0;
  }
  return static_cast<uint32_t>(value_.ToNodeSet(nullptr).size());
}

Node* XPathResult::IterateNext(bindings::ExceptionState& exception_state) {
  if (ResultType() != kUnorderedNodeIteratorType &&
      ResultType() != kOrderedNodeIteratorType) {
    exception_state.ThrowTypeError("The result type is not an iterator.");
    return nullptr;
  }
  if (InvalidIteratorState()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "The document has mutated since the result was returned.");
    return nullptr;
  }
  if (node_set_position_ + 1 > GetNodeSet().size()) {
    return nullptr;
  }
  return GetNodeSet()[node_set_position_++];
}

Node* XPathResult::SnapshotItem(uint32_t index,
                                bindings::ExceptionState& exception_state) {
  if (ResultType() != kUnorderedNodeSnapshotType &&
      ResultType() != kOrderedNodeSnapshotType) {
    exception_state.ThrowTypeError("The result type is not a snapshot.");
    return nullptr;
  }
  const xpath::NodeSet& nodes = value_.ToNodeSet(nullptr);
  if (index >= nodes.size()) {
    return nullptr;
  }
  return nodes[index];
}

}  // namespace mitto
