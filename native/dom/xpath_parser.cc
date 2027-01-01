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

#include "mitto/dom/xpath_parser.h"

#include <stdint.h>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/window.h"
#include "mitto/dom/xpath_expression_node.h"
#include "mitto/dom/xpath_functions.h"
#include "mitto/dom/xpath_path.h"
#include "mitto/dom/xpath_predicate.h"
#include "mitto/dom/xpath_step.h"
#include "mitto/dom/xpath_util.h"
#include "mitto/dom/xpath_value.h"
#include "mitto/dom/xpath_variable_reference.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto::xpath {

// The predicates of a step or a filter, and the arguments of a function, as
// the grammar collects them.
class PredicateList final : public cppgc::GarbageCollected<PredicateList> {
 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(items); }
  HeapVector<Predicate> items;
};

class ArgumentList final : public cppgc::GarbageCollected<ArgumentList> {
 public:
  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(items); }
  HeapVector<Expression> items;
};

// Holds everything the parser makes until it is done, since its stack is not
// where the collector looks, as Blink's grammar holds its values in
// Persistents.
class ParseArena final : public cppgc::GarbageCollected<ParseArena> {
 public:
  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(nodes);
    visitor->Trace(node_tests);
    visitor->Trace(predicate_lists);
    visitor->Trace(argument_lists);
  }

  HeapVector<ParseNode> nodes;
  HeapVector<Step::NodeTest> node_tests;
  HeapVector<PredicateList> predicate_lists;
  HeapVector<ArgumentList> argument_lists;
};

struct CPPGC_PLUGIN_IGNORE(
    "The parser's arena holds them.") Parser::SemanticValue {
  // A token's.
  std::u16string string;
  int value = 0;
  // What a rule made.
  RAW_PTR_EXCLUSION ParseNode* node = nullptr;
  RAW_PTR_EXCLUSION Step::NodeTest* node_test = nullptr;
  RAW_PTR_EXCLUSION PredicateList* predicates = nullptr;
  RAW_PTR_EXCLUSION ArgumentList* arguments = nullptr;
};

namespace {

// The tables that Bison 3.8.2 made of Blink's xpath_grammar.y, in
// xpath_grammar_generated.cc of the Engine Release.
constexpr int kNumTokens = 30;   // YYNTOKENS
constexpr int kLast = 122;       // yylast_
constexpr int kFinalState = 47;  // yyfinal_
constexpr int kPactNinf = -44;   // yypact_ninf_
constexpr int kTableNinf = -1;   // yytable_ninf_
constexpr int kUndefinedSymbol = 2;

constexpr std::array<int8_t, 94> kPact = {
    77,  77,  -44, -9,  -4,  18,  -44, -44, -44, -44, -44, 19,  -2,  -44,
    77,  -44, 36,  -44, -44, 13,  -44, 11,  19,  -2,  -44, 19,  -44, 21,
    -44, 17,  34,  38,  44,  46,  20,  49,  -44, -44, 25,  -3,  59,  77,
    -44, 19,  -44, 13,  29,  -44, -2,  -2,  19,  19,  -44, 13,  19,  95,
    -2,  -2,  77,  77,  77,  77,  77,  77,  77,  -44, 30,  -44, -44, -44,
    0,   -44, 31,  -44, -44, -44, -44, -44, -44, -44, 13,  13,  38,  44,
    46,  20,  49,  49,  -44, -44, -44, 77,  -44, -44};

constexpr std::array<int8_t, 94> kDefact = {
    0,  0,  16, 0,  0,  0,  31, 29, 32, 28, 26, 21, 5,  17, 0,  27, 0,  41, 4,
    3,  8,  0,  21, 0,  15, 45, 33, 60, 39, 42, 2,  47, 49, 51, 53, 55, 58, 61,
    0,  0,  0,  0,  12, 22, 23, 6,  0,  1,  0,  0,  21, 21, 11, 7,  46, 0,  0,
    0,  0,  0,  0,  0,  0,  0,  0,  18, 0,  19, 34, 38, 0,  36, 0,  24, 30, 9,
    10, 14, 13, 40, 43, 44, 48, 50, 52, 54, 56, 57, 59, 20, 35, 0,  25, 37};

constexpr std::array<int8_t, 27> kPgoto = {
    -44, 2,   -44, -44, -11, -43, -44, 35, -18, 33, -36, -16, -44, -44,
    -44, -44, -32, -44, 5,   -44, -44, 3,  8,   -5, 1,   -23, -1};

constexpr std::array<int8_t, 27> kDefgoto = {
    0,  69, 17, 18, 19, 20, 21, 22, 42, 43, 44, 23, 24, 25,
    26, 70, 71, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36};

constexpr std::array<int8_t, 123> kTable = {
    37, 45, 16, 49, 52, 75, 76, 73, 2,  3,  4,  66, 53, 57, 38, 9,  46, 11,
    73, 39, 13, 67, 3,  4,  90, 15, 62, 63, 91, 49, 50, 10, 77, 78, 48, 10,
    47, 49, 56, 86, 87, 40, 58, 72, 41, 80, 81, 59, 60, 65, 55, 61, 64, 74,
    89, 84, 51, 92, 54, 93, 79, 82, 85, 88, 49, 49, 1,  83, 0,  2,  3,  4,
    5,  6,  7,  8,  9,  10, 11, 0,  12, 13, 14, 68, 1,  0,  15, 2,  3,  4,
    5,  6,  7,  8,  9,  10, 11, 0,  12, 13, 14, 0,  0,  0,  15, 2,  3,  4,
    5,  6,  7,  8,  9,  10, 11, 0,  12, 13, 14, 0,  0,  0,  15};

constexpr std::array<int8_t, 123> kCheck = {
    1,  12, 0,  19, 22, 48, 49, 43, 10, 11, 12, 14, 23, 29, 23, 17, 14, 19,
    54, 23, 22, 24, 11, 12, 24, 27, 6,  7,  28, 45, 19, 18, 50, 51, 21, 18,
    0,  53, 21, 62, 63, 23, 8,  41, 25, 56, 57, 9,  4,  24, 29, 5,  3,  24,
    24, 60, 21, 26, 25, 91, 55, 58, 61, 64, 80, 81, 7,  59, -1, 10, 11, 12,
    13, 14, 15, 16, 17, 18, 19, -1, 21, 22, 23, 24, 7,  -1, 27, 10, 11, 12,
    13, 14, 15, 16, 17, 18, 19, -1, 21, 22, 23, -1, -1, -1, 27, 10, 11, 12,
    13, 14, 15, 16, 17, 18, 19, -1, 21, 22, 23, -1, -1, -1, 27};

// The symbol on the left of each rule, and how many symbols its right has.
constexpr std::array<int8_t, 62> kR1 = {
    0,  30, 31, 32, 32, 33, 33, 33, 34, 34, 34, 35, 35, 35, 35, 35,
    36, 36, 37, 37, 37, 38, 38, 39, 39, 40, 41, 42, 42, 43, 43, 43,
    43, 43, 44, 44, 45, 45, 46, 47, 47, 48, 48, 48, 48, 49, 49, 50,
    50, 51, 51, 52, 52, 53, 53, 54, 54, 54, 55, 55, 56, 56};

constexpr std::array<int8_t, 62> kR2 = {
    0, 2, 1, 1, 1, 1, 2, 2, 1, 3, 3, 2, 2, 3, 3, 1, 1, 1, 3, 3, 4,
    0, 1, 1, 2, 3, 1, 1, 1, 1, 3, 1, 1, 1, 3, 4, 1, 3, 1, 1, 3, 1,
    1, 3, 3, 1, 2, 1, 3, 1, 3, 1, 3, 1, 3, 1, 3, 3, 1, 3, 1, 2};

// The grammar's symbol of a token, as Bison's yytranslate_() gives it.
int SymbolOf(int token_type) {
  if (token_type <= 0) {
    return 0;
  }
  if (token_type >= Parser::kMulOp && token_type <= Parser::kXPathError) {
    return token_type - Parser::kMulOp + 3;
  }
  switch (token_type) {
    case '/':
      return 21;
    case '@':
      return 22;
    case '(':
      return 23;
    case ')':
      return 24;
    case '[':
      return 25;
    case ']':
      return 26;
    case '.':
      return 27;
    case ',':
      return 28;
    case '|':
      return 29;
    default:
      return kUndefinedSymbol;
  }
}

// The state after `symbol`, a rule's left side, from `state`, as Bison's
// yy_lr_goto_state_() finds it.
int GotoState(int state, int symbol) {
  const int r = kPgoto[symbol - kNumTokens] + state;
  if (0 <= r && r <= kLast && kCheck[r] == state) {
    return kTable[r];
  }
  return kDefgoto[symbol - kNumTokens];
}

enum class XMLCat { kNameStart, kNameCont, kNotPartOfName };

// Blink's CharCat(), which reads a code unit's general category, so that a
// surrogate is part of no name.
XMLCat CharCat(char16_t c) {
  if (c == '_') {
    return XMLCat::kNameStart;
  }
  if (c == '.' || c == '-') {
    return XMLCat::kNameCont;
  }
  switch (u_charType(c)) {
    case U_UPPERCASE_LETTER:
    case U_LOWERCASE_LETTER:
    case U_OTHER_LETTER:
    case U_TITLECASE_LETTER:
    case U_LETTER_NUMBER:
      return XMLCat::kNameStart;
    case U_NON_SPACING_MARK:
    case U_COMBINING_SPACING_MARK:
    case U_ENCLOSING_MARK:
    case U_MODIFIER_LETTER:
    case U_DECIMAL_DIGIT_NUMBER:
      return XMLCat::kNameCont;
    default:
      return XMLCat::kNotPartOfName;
  }
}

bool IsAxisName(std::u16string_view name, Step::Axis& axis) {
  static constexpr struct {
    std::u16string_view name;
    Step::Axis axis;
  } kAxisNames[] = {
      {u"ancestor", Step::kAncestorAxis},
      {u"ancestor-or-self", Step::kAncestorOrSelfAxis},
      {u"attribute", Step::kAttributeAxis},
      {u"child", Step::kChildAxis},
      {u"descendant", Step::kDescendantAxis},
      {u"descendant-or-self", Step::kDescendantOrSelfAxis},
      {u"following", Step::kFollowingAxis},
      {u"following-sibling", Step::kFollowingSiblingAxis},
      {u"namespace", Step::kNamespaceAxis},
      {u"parent", Step::kParentAxis},
      {u"preceding", Step::kPrecedingAxis},
      {u"preceding-sibling", Step::kPrecedingSiblingAxis},
      {u"self", Step::kSelfAxis},
  };
  for (const auto& entry : kAxisNames) {
    if (entry.name == name) {
      axis = entry.axis;
      return true;
    }
  }
  return false;
}

bool IsNodeTypeName(std::u16string_view name) {
  return name == u"comment" || name == u"text" ||
         name == u"processing-instruction" || name == u"node";
}

bool IsAsciiDigit(char16_t c) {
  return c >= '0' && c <= '9';
}

// WTF's String::StripWhiteSpace().
std::u16string StripWhiteSpace(const std::u16string& text) {
  size_t start = 0;
  size_t end = text.size();
  while (start < end && IsSpaceOrNewline(text[start])) {
    ++start;
  }
  while (end > start && IsSpaceOrNewline(text[end - 1])) {
    --end;
  }
  return text.substr(start, end - start);
}

}  // namespace

Parser::Parser(v8::Isolate* isolate) : isolate_(isolate) {}

Parser::~Parser() = default;

// Whether the token can be a binary operator after the one before it, which
// tells "*", "div", "and", "or" and "mod" from a name test, as XPath's lexical
// structure says.
bool Parser::IsBinaryOperatorContext() const {
  switch (last_token_type_) {
    case kEnd:
    case '@':
    case kAxisName:
    case '(':
    case '[':
    case ',':
    case kAnd:
    case kOr:
    case kMulOp:
    case '/':
    case kSlashSlash:
    case '|':
    case kPlus:
    case kMinus:
    case kEqOp:
    case kRelOp:
      return false;
    default:
      return true;
  }
}

void Parser::SkipWS() {
  while (next_pos_ < data_.size() && IsXMLSpace(data_[next_pos_])) {
    ++next_pos_;
  }
}

Parser::Token Parser::MakeTokenAndAdvance(int type, int advance) {
  next_pos_ += advance;
  return Token{.type = type};
}

Parser::Token Parser::MakeTokenAndAdvance(int type, int value, int advance) {
  next_pos_ += advance;
  return Token{.type = type, .value = value};
}

// The next character, if it is there and below 0xFF, or 0.
char Parser::PeekAheadHelper() const {
  if (next_pos_ + 1 >= data_.size()) {
    return 0;
  }
  const char16_t next = data_[next_pos_ + 1];
  return next >= 0xff ? 0 : static_cast<char>(next);
}

char Parser::PeekCurHelper() const {
  if (next_pos_ >= data_.size()) {
    return 0;
  }
  const char16_t next = data_[next_pos_];
  return next >= 0xff ? 0 : static_cast<char>(next);
}

Parser::Token Parser::LexString() {
  const char16_t delimiter = data_[next_pos_];
  const size_t start_pos = next_pos_ + 1;
  for (next_pos_ = start_pos; next_pos_ < data_.size(); ++next_pos_) {
    if (data_[next_pos_] == delimiter) {
      std::u16string value = data_.substr(start_pos, next_pos_ - start_pos);
      ++next_pos_;
      return Token{.type = kLiteral, .string = std::move(value)};
    }
  }
  // No closing delimiter.
  return Token{.type = kXPathError};
}

Parser::Token Parser::LexNumber() {
  const size_t start_pos = next_pos_;
  bool seen_dot = false;
  for (; next_pos_ < data_.size(); ++next_pos_) {
    const char16_t c = data_[next_pos_];
    if (c >= 0xff) {
      break;
    }
    if (!IsAsciiDigit(c)) {
      if (c == '.' && !seen_dot) {
        seen_dot = true;
      } else {
        break;
      }
    }
  }
  return Token{.type = kNumber,
               .string = data_.substr(start_pos, next_pos_ - start_pos)};
}

bool Parser::LexNCName(std::u16string& name) {
  const size_t start_pos = next_pos_;
  if (next_pos_ >= data_.size()) {
    return false;
  }
  if (CharCat(data_[next_pos_]) != XMLCat::kNameStart) {
    return false;
  }
  for (; next_pos_ < data_.size(); ++next_pos_) {
    if (CharCat(data_[next_pos_]) == XMLCat::kNotPartOfName) {
      break;
    }
  }
  name = data_.substr(start_pos, next_pos_ - start_pos);
  return true;
}

bool Parser::LexQName(std::u16string& name) {
  std::u16string n1;
  if (!LexNCName(n1)) {
    return false;
  }
  SkipWS();
  // Blink looks one character past the colon it expects, so a prefixed
  // variable name ends at the colon.
  if (PeekAheadHelper() != ':') {
    name = n1;
    return true;
  }
  std::u16string n2;
  if (!LexNCName(n2)) {
    return false;
  }
  name = base::StrCat({n1, u":", n2});
  return true;
}

Parser::Token Parser::NextTokenInternal() {
  SkipWS();
  if (next_pos_ >= data_.size()) {
    return Token{.type = kEnd};
  }

  const char code = PeekCurHelper();
  switch (code) {
    case '(':
    case ')':
    case '[':
    case ']':
    case '@':
    case ',':
    case '|':
      return MakeTokenAndAdvance(code);
    case '\'':
    case '\"':
      return LexString();
    case '0':
    case '1':
    case '2':
    case '3':
    case '4':
    case '5':
    case '6':
    case '7':
    case '8':
    case '9':
      return LexNumber();
    case '.': {
      const char next = PeekAheadHelper();
      if (next == '.') {
        return MakeTokenAndAdvance(kDotDot, 2);
      }
      if (IsAsciiDigit(next)) {
        return LexNumber();
      }
      return MakeTokenAndAdvance('.');
    }
    case '/':
      if (PeekAheadHelper() == '/') {
        return MakeTokenAndAdvance(kSlashSlash, 2);
      }
      return MakeTokenAndAdvance('/');
    case '+':
      return MakeTokenAndAdvance(kPlus);
    case '-':
      return MakeTokenAndAdvance(kMinus);
    case '=':
      return MakeTokenAndAdvance(kEqOp, EqTestOp::kOpcodeEqual, 1);
    case '!':
      if (PeekAheadHelper() == '=') {
        return MakeTokenAndAdvance(kEqOp, EqTestOp::kOpcodeNotEqual, 2);
      }
      return Token{.type = kXPathError};
    case '<':
      if (PeekAheadHelper() == '=') {
        return MakeTokenAndAdvance(kRelOp, EqTestOp::kOpcodeLessOrEqual, 2);
      }
      return MakeTokenAndAdvance(kRelOp, EqTestOp::kOpcodeLessThan, 1);
    case '>':
      if (PeekAheadHelper() == '=') {
        return MakeTokenAndAdvance(kRelOp, EqTestOp::kOpcodeGreaterOrEqual, 2);
      }
      return MakeTokenAndAdvance(kRelOp, EqTestOp::kOpcodeGreaterThan, 1);
    case '*':
      if (IsBinaryOperatorContext()) {
        return MakeTokenAndAdvance(kMulOp, NumericOp::kOpMul, 1);
      }
      ++next_pos_;
      return Token{.type = kNameTest, .string = u"*"};
    case '$': {
      ++next_pos_;
      std::u16string name;
      if (!LexQName(name)) {
        return Token{.type = kXPathError};
      }
      return Token{.type = kVariableReference, .string = std::move(name)};
    }
    default:
      break;
  }

  std::u16string name;
  if (!LexNCName(name)) {
    return Token{.type = kXPathError};
  }
  SkipWS();
  // An operator name, where an operator can be.
  if (IsBinaryOperatorContext()) {
    if (name == u"and") {
      return Token{.type = kAnd};
    }
    if (name == u"or") {
      return Token{.type = kOr};
    }
    if (name == u"mod") {
      return Token{.type = kMulOp, .value = NumericOp::kOpMod};
    }
    if (name == u"div") {
      return Token{.type = kMulOp, .value = NumericOp::kOpDiv};
    }
  }

  if (PeekCurHelper() == ':') {
    ++next_pos_;
    if (PeekCurHelper() == ':') {
      ++next_pos_;
      // "::" follows only an axis name.
      Step::Axis axis;
      if (IsAxisName(name, axis)) {
        return Token{.type = kAxisName, .value = axis};
      }
      return Token{.type = kXPathError};
    }
    // A qualified name, or a prefix and "*".
    SkipWS();
    if (PeekCurHelper() == '*') {
      ++next_pos_;
      return Token{.type = kNameTest, .string = base::StrCat({name, u":*"})};
    }
    std::u16string n2;
    if (!LexNCName(n2)) {
      return Token{.type = kXPathError};
    }
    name = base::StrCat({name, u":", n2});
  }

  SkipWS();
  if (PeekCurHelper() == '(') {
    // A node type or a function name, which leaves the "(" for later.
    if (IsNodeTypeName(name)) {
      if (name == u"processing-instruction") {
        return Token{.type = kPI, .string = std::move(name)};
      }
      return Token{.type = kNodeType, .string = std::move(name)};
    }
    return Token{.type = kFunctionName, .string = std::move(name)};
  }
  return Token{.type = kNameTest, .string = std::move(name)};
}

Parser::Token Parser::NextToken() {
  Token token = NextTokenInternal();
  last_token_type_ = token.type;
  return token;
}

bool Parser::IncumbentMayAccess(v8::Local<v8::Context> target) const {
  v8::Local<v8::Context> incumbent = isolate_->GetIncumbentContext();
  if (incumbent.IsEmpty()) {
    incumbent = isolate_->GetCurrentContext();
  }
  if (incumbent == target) {
    return true;
  }
  // BindingSecurity::ShouldAllowAccessToV8Context() between two windows.
  const Window* const accessing = Window::From(isolate_, incumbent);
  const Window* const accessed = Window::From(isolate_, target);
  return accessing && accessed && Window::CanAccess(*accessing, *accessed);
}

bool Parser::ExpandQName(const std::u16string& q_name,
                         std::u16string& local_name,
                         std::optional<std::u16string>& namespace_uri) {
  const size_t colon = q_name.find(':');
  if (colon == std::u16string::npos) {
    local_name = q_name;
    return true;
  }
  if (resolver_.IsEmpty()) {
    return false;
  }
  const std::optional<std::u16string> uri =
      LookupNamespaceURI(q_name.substr(0, colon));
  if (!uri) {
    return false;
  }
  namespace_uri = *uri;
  local_name = q_name.substr(colon + 1);
  return true;
}

std::optional<std::u16string> Parser::LookupNamespaceURI(
    const std::u16string& prefix) {
  // Blink calls the resolver in a verbose TryCatch, so V8 reports what the
  // page's script throws, a getter of lookupNamespaceURI or the function, to
  // the message listener, which fires the error event of the resolver's realm
  // and tells the console. What V8 throws without running script, such as a
  // get from a revoked proxy, it reports to no one.
  v8::TryCatch try_catch(isolate_);
  try_catch.SetVerbose(true);
  // Web IDL's "call a user object's operation": the resolver itself if it
  // can be called, with no `this`, and otherwise its lookupNamespaceURI,
  // with the resolver for `this`, as Blink's V8XPathNSResolver calls it, in
  // the resolver's realm. A resolver of no realm, such as a revoked proxy
  // of an object, gets Blink's SecurityError from C++, which no one hears.
  v8::Local<v8::Context> context;
  if (!resolver_->GetCreationContext(isolate_).ToLocal(&context)) {
    return std::nullopt;
  }
  // Blink's CallbackInterfaceBase gives a resolver that is not callable a
  // realm only if the incumbent realm may access it, as a window of another
  // origin may not, and otherwise throws its SecurityError from C++, which no
  // one hears. Entering its realm first would read its member as its own. It
  // decides that once, before the first lookup, and keeps it for the rest.
  if (!resolver_->IsCallable()) {
    if (!resolver_reachable_) {
      resolver_reachable_ = IncumbentMayAccess(context);
    }
    if (!*resolver_reachable_) {
      return std::nullopt;
    }
  }
  // Blink's generated XPathNSResolver checks next that the resolver may still
  // run: one of a realm, or given by a script of one, whose context has gone
  // throws its Error from C++, which no one hears, and the prefix stays
  // unresolved.
  if (!ExecutionContext::IsCallbackRunnable(
          isolate_, context, ExecutionContext::Incumbent(isolate_))) {
    return std::nullopt;
  }
  const v8::Context::Scope context_scope(context);
  v8::Local<v8::Function> function;
  v8::Local<v8::Value> receiver = v8::Undefined(isolate_);
  if (resolver_->IsCallable()) {
    function = resolver_.As<v8::Function>();
  } else {
    v8::Local<v8::Value> lookup;
    if (!resolver_
             ->Get(context, v8::String::NewFromUtf8Literal(
                                isolate_, "lookupNamespaceURI"))
             .ToLocal(&lookup)) {
      return std::nullopt;
    }
    // Blink's TypeError for this comes from C++, so no one hears of it.
    if (!lookup->IsFunction()) {
      return std::nullopt;
    }
    function = lookup.As<v8::Function>();
    receiver = resolver_;
  }
  v8::Local<v8::Value> arguments[] = {bindings::ToV8String(isolate_, prefix)};
  v8::Local<v8::Value> result;
  if (!function->Call(context, receiver, 1, arguments).ToLocal(&result)) {
    return std::nullopt;
  }
  // The result's conversion, whose errors Blink's bindings catch and throw
  // again from C++, so that no one hears of them either. A null or undefined
  // result names no namespace.
  const v8::TryCatch conversion(isolate_);
  std::optional<std::u16string> uri;
  if (!bindings::FromV8NullableString(isolate_, result, &uri)) {
    return std::nullopt;
  }
  return uri;
}

Expression* Parser::ParseStatement(const std::u16string& statement,
                                   v8::Local<v8::Object> resolver,
                                   bindings::ExceptionState& exception_state) {
  data_ = statement;
  next_pos_ = 0;
  last_token_type_ = kEnd;
  top_expr_ = nullptr;
  got_namespace_error_ = false;
  resolver_ = resolver;
  arena_ = bindings::MakeGarbageCollected<ParseArena>();

  const bool parsed = Parse();
  arena_.Clear();
  if (!parsed) {
    top_expr_ = nullptr;
    const std::string text = base::UTF16ToUTF8(statement);
    if (got_namespace_error_) {
      exception_state.ThrowDOMException(
          "NamespaceError",
          base::StrCat(
              {"The string '", text, "' contains unresolvable namespaces."}));
    } else {
      exception_state.ThrowDOMException(
          "SyntaxError", base::StrCat({"The string '", text,
                                       "' is not a valid XPath expression."}));
    }
    return nullptr;
  }
  return std::exchange(top_expr_, nullptr);
}

// Bison's lalr1.cc: shift a token, or reduce by a rule, as the tables say,
// until the final state, or an error, which no rule of the grammar recovers
// from.
bool Parser::Parse() {
  struct StackEntry {
    int state;
    SemanticValue value;
  };
  std::vector<StackEntry> stack;
  stack.push_back({.state = 0});
  std::optional<Token> lookahead;

  while (true) {
    const int state = stack.back().state;
    if (state == kFinalState) {
      return true;
    }

    int rule;
    int n = kPact[state];
    bool use_default = n == kPactNinf;
    if (!use_default) {
      if (!lookahead) {
        lookahead = NextToken();
      }
      const int symbol = SymbolOf(lookahead->type);
      n += symbol;
      if (n < 0 || kLast < n || kCheck[n] != symbol) {
        use_default = true;
      } else {
        n = kTable[n];
        if (n > 0) {
          // Shift.
          StackEntry entry{.state = n};
          entry.value.string = std::move(lookahead->string);
          entry.value.value = lookahead->value;
          stack.push_back(std::move(entry));
          lookahead.reset();
          continue;
        }
        if (n == kTableNinf) {
          return false;
        }
        rule = -n;
      }
    }
    if (use_default) {
      rule = kDefact[state];
      if (rule == 0) {
        return false;
      }
    }

    // Reduce.
    const size_t length = kR2[rule];
    CHECK_GT(stack.size(), length);
    std::vector<SemanticValue> values;
    values.reserve(length);
    for (size_t i = stack.size() - length; i < stack.size(); ++i) {
      values.push_back(std::move(stack[i].value));
    }
    SemanticValue result;
    // Bison's default action, $$ = $1. A token's text goes to no symbol that
    // a rule makes, so it stays behind, as copying it on through each rule
    // would take time with the product of its length and their number.
    if (length) {
      result.value = values[0].value;
      result.node = values[0].node;
      result.node_test = values[0].node_test;
      result.predicates = values[0].predicates;
      result.arguments = values[0].arguments;
    }
    if (!Reduce(rule, values, result)) {
      return false;
    }
    stack.resize(stack.size() - length);
    const int next_state = GotoState(stack.back().state, kR1[rule]);
    stack.push_back({.state = next_state, .value = std::move(result)});
  }
}

// Blink's actions of the rules of xpath_grammar.y, by Bison's numbers of
// them. `values` are $1 and on.
bool Parser::Reduce(int rule,
                    base::span<SemanticValue> values,
                    SemanticValue& result) {
  ParseArena& arena = *arena_;
  const auto keep = [&arena](ParseNode* node) {
    arena.nodes.push_back(node);
    return node;
  };
  const auto expression = [values](size_t index) {
    return static_cast<Expression*>(values[index].node);
  };
  const auto location_path = [values](size_t index) {
    return static_cast<LocationPath*>(values[index].node);
  };
  const auto step = [values](size_t index) {
    return static_cast<Step*>(values[index].node);
  };
  const auto make_node_test = [&arena](Step::NodeTest::Kind kind,
                                       std::u16string data = std::u16string(),
                                       std::optional<std::u16string> uri =
                                           std::nullopt) {
    Step::NodeTest* const node_test =
        bindings::MakeGarbageCollected<Step::NodeTest>(kind, std::move(data),
                                                       std::move(uri));
    arena.node_tests.push_back(node_test);
    return node_test;
  };
  const auto predicate_items = [values](size_t index) {
    return values[index].predicates ? &values[index].predicates->items
                                    : nullptr;
  };

  switch (rule) {
    case 2:  // Expr: OrExpr
      top_expr_ = expression(0);
      return true;

    case 3:  // LocationPath: RelativeLocationPath
      location_path(0)->SetAbsolute(false);
      return true;

    case 4:  // LocationPath: AbsoluteLocationPath
      location_path(0)->SetAbsolute(true);
      return true;

    case 5:  // AbsoluteLocationPath: '/'
      result.node = keep(bindings::MakeGarbageCollected<LocationPath>());
      return true;

    case 6:  // AbsoluteLocationPath: '/' RelativeLocationPath
      result.node = values[1].node;
      return true;

    case 7:  // AbsoluteLocationPath: DescendantOrSelf RelativeLocationPath
      result.node = values[1].node;
      location_path(1)->InsertFirstStep(step(0));
      return true;

    case 8: {  // RelativeLocationPath: Step
      LocationPath* const path = bindings::MakeGarbageCollected<LocationPath>();
      keep(path);
      path->AppendStep(step(0));
      result.node = path;
      return true;
    }

    case 9:  // RelativeLocationPath: RelativeLocationPath '/' Step
      location_path(0)->AppendStep(step(2));
      return true;

    case 10:  // RelativeLocationPath: RelativeLocationPath DescendantOrSelf
              // Step
      location_path(0)->AppendStep(step(1));
      location_path(0)->AppendStep(step(2));
      return true;

    case 11:  // Step: NodeTest OptionalPredicateList
      result.node = keep(bindings::MakeGarbageCollected<Step>(
          Step::kChildAxis, values[0].node_test, predicate_items(1)));
      return true;

    case 12:    // Step: kNameTest OptionalPredicateList
    case 14: {  // Step: AxisSpecifier kNameTest OptionalPredicateList
      const size_t name_index = rule == 12 ? 0 : 1;
      std::u16string local_name;
      std::optional<std::u16string> namespace_uri;
      if (!ExpandQName(values[name_index].string, local_name, namespace_uri)) {
        got_namespace_error_ = true;
        return false;
      }
      const Step::Axis axis = rule == 12
                                  ? Step::kChildAxis
                                  : static_cast<Step::Axis>(values[0].value);
      result.node = keep(bindings::MakeGarbageCollected<Step>(
          axis,
          make_node_test(Step::NodeTest::kNameTest, std::move(local_name),
                         std::move(namespace_uri)),
          predicate_items(name_index + 1)));
      return true;
    }

    case 13:  // Step: AxisSpecifier NodeTest OptionalPredicateList
      result.node = keep(bindings::MakeGarbageCollected<Step>(
          static_cast<Step::Axis>(values[0].value), values[1].node_test,
          predicate_items(2)));
      return true;

    case 15:  // Step: AbbreviatedStep
    case 16:  // AxisSpecifier: kAxisName
      return true;

    case 17:  // AxisSpecifier: '@'
      result.value = Step::kAttributeAxis;
      return true;

    case 18: {  // NodeTest: kNodeType '(' ')'
      const std::u16string& type = values[0].string;
      if (type == u"node") {
        result.node_test = make_node_test(Step::NodeTest::kAnyNodeTest);
      } else if (type == u"text") {
        result.node_test = make_node_test(Step::NodeTest::kTextNodeTest);
      } else {
        CHECK(type == u"comment");
        result.node_test = make_node_test(Step::NodeTest::kCommentNodeTest);
      }
      return true;
    }

    case 19:  // NodeTest: kPI '(' ')'
      result.node_test =
          make_node_test(Step::NodeTest::kProcessingInstructionNodeTest);
      return true;

    case 20:  // NodeTest: kPI '(' kLiteral ')'
      result.node_test =
          make_node_test(Step::NodeTest::kProcessingInstructionNodeTest,
                         StripWhiteSpace(values[2].string));
      return true;

    case 21:  // OptionalPredicateList: %empty
      result.predicates = nullptr;
      return true;

    case 22:  // OptionalPredicateList: PredicateList
      return true;

    case 23: {  // PredicateList: Predicate
      PredicateList* const list =
          bindings::MakeGarbageCollected<PredicateList>();
      arena.predicate_lists.push_back(list);
      list->items.push_back(
          bindings::MakeGarbageCollected<Predicate>(expression(0)));
      result.node = nullptr;
      result.predicates = list;
      return true;
    }

    case 24:  // PredicateList: PredicateList Predicate
      values[0].predicates->items.push_back(
          bindings::MakeGarbageCollected<Predicate>(expression(1)));
      return true;

    case 25:  // Predicate: '[' Expr ']'
      result.node = values[1].node;
      return true;

    case 26:  // DescendantOrSelf: kSlashSlash
      result.node = keep(bindings::MakeGarbageCollected<Step>(
          Step::kDescendantOrSelfAxis,
          make_node_test(Step::NodeTest::kAnyNodeTest), nullptr));
      return true;

    case 27:  // AbbreviatedStep: '.'
      result.node = keep(bindings::MakeGarbageCollected<Step>(
          Step::kSelfAxis, make_node_test(Step::NodeTest::kAnyNodeTest),
          nullptr));
      return true;

    case 28:  // AbbreviatedStep: kDotDot
      result.node = keep(bindings::MakeGarbageCollected<Step>(
          Step::kParentAxis, make_node_test(Step::NodeTest::kAnyNodeTest),
          nullptr));
      return true;

    case 29:  // PrimaryExpr: kVariableReference
      result.node = keep(bindings::MakeGarbageCollected<VariableReference>());
      return true;

    case 30:  // PrimaryExpr: '(' Expr ')'
      result.node = values[1].node;
      return true;

    case 31:  // PrimaryExpr: kLiteral
      result.node = keep(
          bindings::MakeGarbageCollected<StringExpression>(values[0].string));
      return true;

    case 32:  // PrimaryExpr: kNumber
      result.node = keep(bindings::MakeGarbageCollected<Number>(
          StringToDouble(values[0].string).value_or(0)));
      return true;

    case 33:  // PrimaryExpr: FunctionCall
      return true;

    case 34:    // FunctionCall: kFunctionName '(' ')'
    case 35: {  // FunctionCall: kFunctionName '(' ArgumentList ')'
      // Blink aborts on a function it does not know, or one that takes
      // another number of arguments.
      Function* const function = CreateFunction(
          values[0].string, rule == 35 ? &values[2].arguments->items : nullptr);
      if (!function) {
        return false;
      }
      result.node = keep(function);
      return true;
    }

    case 36: {  // ArgumentList: Argument
      ArgumentList* const list = bindings::MakeGarbageCollected<ArgumentList>();
      arena.argument_lists.push_back(list);
      list->items.push_back(expression(0));
      result.node = nullptr;
      result.arguments = list;
      return true;
    }

    case 37:  // ArgumentList: ArgumentList ',' Argument
      values[0].arguments->items.push_back(expression(2));
      return true;

    case 38:  // Argument: Expr
    case 39:  // UnionExpr: PathExpr
      return true;

    case 40: {  // UnionExpr: UnionExpr '|' PathExpr
      Union* const union_expression = bindings::MakeGarbageCollected<Union>();
      keep(union_expression);
      union_expression->AddSubExpression(expression(0));
      union_expression->AddSubExpression(expression(2));
      result.node = union_expression;
      return true;
    }

    case 41:  // PathExpr: LocationPath
    case 42:  // PathExpr: FilterExpr
      return true;

    case 43:  // PathExpr: FilterExpr '/' RelativeLocationPath
      location_path(2)->SetAbsolute(true);
      result.node = keep(bindings::MakeGarbageCollected<Path>(
          expression(0), location_path(2)));
      return true;

    case 44:  // PathExpr: FilterExpr DescendantOrSelf RelativeLocationPath
      location_path(2)->InsertFirstStep(step(1));
      location_path(2)->SetAbsolute(true);
      result.node = keep(bindings::MakeGarbageCollected<Path>(
          expression(0), location_path(2)));
      return true;

    case 45:  // FilterExpr: PrimaryExpr
      return true;

    case 46:  // FilterExpr: PrimaryExpr PredicateList
      result.node = keep(bindings::MakeGarbageCollected<Filter>(
          expression(0), values[1].predicates->items));
      return true;

    case 47:  // OrExpr: AndExpr
      return true;

    case 48:  // OrExpr: OrExpr kOr AndExpr
      result.node = keep(bindings::MakeGarbageCollected<LogicalOp>(
          LogicalOp::kOpOr, expression(0), expression(2)));
      return true;

    case 49:  // AndExpr: EqualityExpr
      return true;

    case 50:  // AndExpr: AndExpr kAnd EqualityExpr
      result.node = keep(bindings::MakeGarbageCollected<LogicalOp>(
          LogicalOp::kOpAnd, expression(0), expression(2)));
      return true;

    case 51:  // EqualityExpr: RelationalExpr
      return true;

    case 52:  // EqualityExpr: EqualityExpr kEqOp RelationalExpr
    case 54:  // RelationalExpr: RelationalExpr kRelOp AdditiveExpr
      result.node = keep(bindings::MakeGarbageCollected<EqTestOp>(
          static_cast<EqTestOp::Opcode>(values[1].value), expression(0),
          expression(2)));
      return true;

    case 53:  // RelationalExpr: AdditiveExpr
    case 55:  // AdditiveExpr: MultiplicativeExpr
      return true;

    case 56:  // AdditiveExpr: AdditiveExpr kPlus MultiplicativeExpr
      result.node = keep(bindings::MakeGarbageCollected<NumericOp>(
          NumericOp::kOpAdd, expression(0), expression(2)));
      return true;

    case 57:  // AdditiveExpr: AdditiveExpr kMinus MultiplicativeExpr
      result.node = keep(bindings::MakeGarbageCollected<NumericOp>(
          NumericOp::kOpSub, expression(0), expression(2)));
      return true;

    case 58:  // MultiplicativeExpr: UnaryExpr
      return true;

    case 59:  // MultiplicativeExpr: MultiplicativeExpr kMulOp UnaryExpr
      result.node = keep(bindings::MakeGarbageCollected<NumericOp>(
          static_cast<NumericOp::Opcode>(values[1].value), expression(0),
          expression(2)));
      return true;

    case 60:  // UnaryExpr: UnionExpr
      return true;

    case 61: {  // UnaryExpr: kMinus UnaryExpr
      Negative* const negative = bindings::MakeGarbageCollected<Negative>();
      keep(negative);
      negative->AddSubExpression(expression(1));
      result.node = negative;
      return true;
    }
  }
  NOTREACHED();
}

}  // namespace mitto::xpath
