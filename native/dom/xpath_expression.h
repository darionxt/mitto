// Copyright 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006 Apple Computer, Inc.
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
