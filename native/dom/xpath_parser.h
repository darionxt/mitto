// Copyright 2005 Maksim Orlovich <maksim@kde.org>
// Copyright (C) 2006 Apple Computer, Inc.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright 2005 Frerich Raabe <raabe@kde.org>
// Copyright (C) 2006 Apple Inc. All rights reserved.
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
// Copyright (C) 2002-2015, 2018-2021 Free Software Foundation, Inc.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.
//
// As a special exception, you may create a larger work that contains
// part or all of the Bison parser skeleton and distribute that work
// under terms of your choice, so long as that work isn't itself a
// parser generator using the skeleton or a modified version thereof
// as a parser skeleton.  Alternatively, if you modify or redistribute
// the parser skeleton itself, you may (at your option) remove this
// special exception, which will cause the skeleton and the resulting
// Bison output files to be licensed under the GNU General Public
// License without this special exception.
//
// This special exception was added by the Free Software Foundation in
// version 2.2 of Bison.
//
// XPath's parser, as Blink's xpath::Parser reads an expression: Blink's
// lexer, which tells an operator name from a name test by the token before
// it, and an LALR(1) parser driven by the tables that Bison made of Blink's
// grammar, so that what parses, where it fails, and when a prefix is
// resolved through the page's resolver are Blink's.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_parser.h
// Upstream: third_party/blink/renderer/core/xml/xpath_parser.cc
// Upstream: third_party/blink/renderer/core/xml/xpath_grammar.y
// Upstream: third_party/blink/renderer/core/xml/xpath_grammar_generated.cc

#ifndef MITTO_DOM_XPATH_PARSER_H_
#define MITTO_DOM_XPATH_PARSER_H_

#include <stddef.h>

#include <optional>
#include <string>

#include "base/containers/span.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ptr_exclusion.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}

namespace xpath {

class Expression;
class ParseArena;

// Lives on the stack for one expression.
class Parser {
 public:
  explicit Parser(v8::Isolate* isolate);
  Parser(const Parser&) = delete;
  Parser& operator=(const Parser&) = delete;
  ~Parser();

  // The expression that `statement` is, with its prefixes resolved through
  // `resolver`, a page's XPathNSResolver, or empty for none. Throws Blink's
  // SyntaxError or NamespaceError and returns null if it is none.
  Expression* ParseStatement(const std::u16string& statement,
                             v8::Local<v8::Object> resolver,
                             bindings::ExceptionState& exception_state);

  // The token codes of Blink's grammar: a character for a token of one, and
  // Bison's numbers for the others.
  enum TokenType : int {
    kEnd = 0,
    kMulOp = 258,
    kEqOp,
    kRelOp,
    kPlus,
    kMinus,
    kOr,
    kAnd,
    kAxisName,
    kNodeType,
    kPI,
    kFunctionName,
    kLiteral,
    kVariableReference,
    kNumber,
    kDotDot,
    kSlashSlash,
    kNameTest,
    kXPathError,
  };

  struct Token {
    int type;
    std::u16string string;
    // An axis's Step::Axis, or an operator's opcode.
    int value = 0;
  };

  // What the parser holds for a symbol on its stack (xpath_parser.cc).
  struct SemanticValue;

 private:
  // The lexer.
  Token NextToken();
  Token NextTokenInternal();
  bool IsBinaryOperatorContext() const;
  void SkipWS();
  Token MakeTokenAndAdvance(int type, int advance = 1);
  Token MakeTokenAndAdvance(int type, int value, int advance);
  char PeekAheadHelper() const;
  char PeekCurHelper() const;
  Token LexString();
  Token LexNumber();
  bool LexNCName(std::u16string& name);
  bool LexQName(std::u16string& name);

  // The local name and namespace of the name test `q_name`, or false if its
  // prefix resolves to none.
  bool ExpandQName(const std::u16string& q_name,
                   std::u16string& local_name,
                   std::optional<std::u16string>& namespace_uri);
  // Whether the incumbent realm may access `target`, a resolver's realm.
  bool IncumbentMayAccess(v8::Local<v8::Context> target) const;
  // The namespace that `prefix` names by the resolver, or nothing for null
  // or a failed call.
  std::optional<std::u16string> LookupNamespaceURI(
      const std::u16string& prefix);

  // Runs the grammar's tables over the tokens, and returns whether the
  // expression parsed.
  bool Parse();
  // Runs rule `rule` over the values `values` of its right-hand side, into
  // `result`, and returns false where Blink's action aborts the parse.
  bool Reduce(int rule,
              base::span<SemanticValue> values,
              SemanticValue& result);

  const raw_ptr<v8::Isolate> isolate_;
  std::u16string data_;
  size_t next_pos_ = 0;
  int last_token_type_ = kEnd;
  v8::Local<v8::Object> resolver_;
  // Whether the incumbent realm may access the realm of a resolver that is not
  // callable, decided once, as Blink's CallbackInterfaceBase decides it as the
  // argument is converted, whatever document.domain changes in a lookup.
  std::optional<bool> resolver_reachable_;
  bool got_namespace_error_ = false;
  cppgc::Persistent<ParseArena> arena_;
  // RAW_PTR_EXCLUSION: on the stack, and held by the arena.
  RAW_PTR_EXCLUSION Expression* top_expr_ = nullptr;
};

}  // namespace xpath
}  // namespace mitto

#endif  // MITTO_DOM_XPATH_PARSER_H_
