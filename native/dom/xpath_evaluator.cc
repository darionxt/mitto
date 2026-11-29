// Copyright 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006 Apple Computer, Inc.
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
// Copyright (C) 2013 Google, Inc.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/xpath_evaluator.h"

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_xpath_evaluator.h"
#include "mitto/dom/document.h"
#include "mitto/dom/node.h"
#include "mitto/dom/xpath_expression.h"
#include "mitto/dom/xpath_result.h"
#include "mitto/dom/xpath_util.h"

namespace mitto {

// static
XPathEvaluator* XPathEvaluator::Create() {
  return bindings::MakeGarbageCollected<XPathEvaluator>();
}

XPathEvaluator::XPathEvaluator() = default;

XPathEvaluator::~XPathEvaluator() = default;

const bindings::WrapperTypeInfo* XPathEvaluator::GetWrapperTypeInfo() const {
  return &bindings::V8XPathEvaluator::kWrapperTypeInfo;
}

XPathExpression* XPathEvaluator::CreateExpression(
    const std::u16string& expression,
    v8::Local<v8::Object> resolver,
    bindings::ExceptionState& exception_state) {
  return XPathExpression::CreateExpression(expression, resolver,
                                           exception_state);
}

Node* XPathEvaluator::CreateNSResolver(Node* node_resolver) {
  // The DOM standard's createNSResolver() gives the node itself.
  return node_resolver;
}

XPathResult* XPathEvaluator::Evaluate(
    const std::u16string& expression,
    Node* context_node,
    v8::Local<v8::Object> resolver,
    uint16_t type,
    v8::Local<v8::Object> in_result,
    bindings::ExceptionState& exception_state) {
  // The node is checked before the expression is parsed.
  if (!xpath::IsValidContextNode(context_node)) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        base::StrCat({"The node provided is '",
                      base::UTF16ToUTF8(context_node->NodeName()),
                      "', which is not a valid context node type."}));
    return nullptr;
  }
  XPathExpression* const parsed =
      CreateExpression(expression, resolver, exception_state);
  if (exception_state.HadException()) {
    return nullptr;
  }
  return parsed->Evaluate(context_node, type, v8::Local<v8::Object>(),
                          exception_state);
}

// Document's members, which Blink's DocumentXPathEvaluator gives through an
// XPathEvaluator that it keeps for the document, which nothing can see.

XPathExpression* Document::CreateExpression(
    const std::u16string& expression,
    v8::Local<v8::Object> resolver,
    bindings::ExceptionState& exception_state) {
  return XPathEvaluator::Create()->CreateExpression(expression, resolver,
                                                    exception_state);
}

Node* Document::CreateNSResolver(Node* node_resolver) {
  return XPathEvaluator::Create()->CreateNSResolver(node_resolver);
}

XPathResult* Document::Evaluate(const std::u16string& expression,
                                Node* context_node,
                                v8::Local<v8::Object> resolver,
                                uint16_t type,
                                v8::Local<v8::Object> in_result,
                                bindings::ExceptionState& exception_state) {
  return XPathEvaluator::Create()->Evaluate(expression, context_node, resolver,
                                            type, in_result, exception_state);
}

}  // namespace mitto
