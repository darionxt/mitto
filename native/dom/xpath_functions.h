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
// XPath's function library, as Blink's xpath_functions.cc evaluates it, and
// the table that the parser finds a function and its number of arguments in.
//
// Upstream: third_party/blink/renderer/core/xml/xpath_functions.h
// Upstream: third_party/blink/renderer/core/xml/xpath_functions.cc

#ifndef MITTO_DOM_XPATH_FUNCTIONS_H_
#define MITTO_DOM_XPATH_FUNCTIONS_H_

#include <stddef.h>

#include <string>

#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/xpath_expression_node.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {
class Element;
class Node;
}  // namespace mitto

namespace mitto::xpath {

class Function : public Expression {
 public:
  Function();
  ~Function() override;

  // Takes `arguments`, which may be null for none, as its sub-expressions.
  void SetArguments(const HeapVector<Expression>* arguments);
  void SetName(const std::u16string& name) { name_ = name; }

 protected:
  Expression* Arg(size_t index) const { return SubExpr(index); }
  size_t ArgCount() const { return SubExprCount(); }

 private:
  std::u16string name_;
};

// The first element of each ID in a tree scope, which id() finds from at most
// one walk of the scope in an evaluation, as Blink's TreeScope keeps an index
// of its IDs, and the tree roots of the nodes it looked from, as Blink's nodes
// keep their tree scope. No script runs while an expression is evaluated, so
// the trees do not change, and each node is in a tree that the evaluation
// holds. Lives on the stack of one evaluation.
class IdIndex {
 public:
  IdIndex();
  IdIndex(const IdIndex&) = delete;
  IdIndex& operator=(const IdIndex&) = delete;
  ~IdIndex();

  // The first element in tree order under `scope` whose ID is `id`, or null.
  // The walk stops there and a later lookup goes on from it.
  Element* Find(Node& scope, const std::u16string& id);

  // `node`'s TreeRoot(), from one walk up to the first ancestor-or-self it
  // already knows.
  Node& TreeRootOf(Node& node);

 private:
  struct ScopeIds {
    ScopeIds();
    ScopeIds(ScopeIds&&);
    ScopeIds& operator=(ScopeIds&&);
    ~ScopeIds();

    // The first element of each ID before `next`.
    absl::flat_hash_map<std::u16string, Element*> elements;
    // The node the walk goes on from, null once it has passed the last.
    CPPGC_PLUGIN_IGNORE("It is in a tree that the evaluation holds.")
    RAW_PTR_EXCLUSION Node* next = nullptr;
  };

  absl::flat_hash_map<const Node*, ScopeIds> scopes_;
  absl::flat_hash_map<const Node*, Node*> roots_;
};

// The function of `name` with `arguments`, null for none, or null if there is
// no such function or it takes another number of arguments, which ends the
// parse with a SyntaxError.
Function* CreateFunction(const std::u16string& name,
                         const HeapVector<Expression>* arguments);

}  // namespace mitto::xpath

#endif  // MITTO_DOM_XPATH_FUNCTIONS_H_
