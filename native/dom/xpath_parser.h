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
  bool got_namespace_error_ = false;
  cppgc::Persistent<ParseArena> arena_;
  // RAW_PTR_EXCLUSION: on the stack, and held by the arena.
  RAW_PTR_EXCLUSION Expression* top_expr_ = nullptr;
};

}  // namespace xpath
}  // namespace mitto

#endif  // MITTO_DOM_XPATH_PARSER_H_
