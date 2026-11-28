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
// An XPath variable reference, such as "$name". The DOM's methods bind no
// variables, so each gives the empty string, as Blink's VariableReference
// gives it for a name that it finds no binding of.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_variable_reference.h
// Upstream: third_party/blink/renderer/core/xml/xpath_variable_reference.cc

#ifndef MITTO_DOM_XPATH_VARIABLE_REFERENCE_H_
#define MITTO_DOM_XPATH_VARIABLE_REFERENCE_H_

#include "mitto/dom/xpath_expression_node.h"

namespace mitto::xpath {

class VariableReference final : public Expression {
 public:
  Value Evaluate(EvaluationContext& context) const override;
  Value::Type ResultType() const override;
};

}  // namespace mitto::xpath

#endif  // MITTO_DOM_XPATH_VARIABLE_REFERENCE_H_
