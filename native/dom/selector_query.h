// Copyright (C) 2011, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2014 Samsung Electronics. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1.  Redistributions of source code must retain the above copyright
//     notice, this list of conditions and the following disclaimer.
// 2.  Redistributions in binary form must reproduce the above copyright
//     notice, this list of conditions and the following disclaimer in the
//     documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
// ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
// THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The selectors of querySelector(), querySelectorAll(), matches() and
// closest(), as Blink's SelectorQuery runs them: parsed by the selector
// parser in native/css for the document of the node they are called on, and
// matched by SelectorChecker.
//
// An empty selector and one that is not valid throw a SyntaxError with
// Blink's messages. A selector with a pseudo-element is valid and matches
// nothing.
//
// Upstream: third_party/blink/renderer/core/css/selector_query.cc

#ifndef MITTO_DOM_SELECTOR_QUERY_H_
#define MITTO_DOM_SELECTOR_QUERY_H_

#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/node.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Element;

class SelectorQuery {
 public:
  // Parses `selectors` for the document of `node`, or throws and returns
  // nullopt.
  static std::optional<SelectorQuery> Parse(
      const std::u16string& selectors,
      const Node& node,
      bindings::ExceptionState& exception_state);
  // The same, but throws nothing, for selectors that no script gave.
  static std::optional<SelectorQuery> TryParse(const std::u16string& selectors,
                                               const Node& node);

  SelectorQuery(SelectorQuery&&);
  SelectorQuery& operator=(SelectorQuery&&);
  ~SelectorQuery();

  // Whether `element` matches, with itself as :scope.
  bool Matches(const Element& element) const;
  // `element` or its closest ancestor that matches, with `element` as :scope.
  Element* Closest(const Element& element) const;
  // The first element inside `root`, in tree order, that matches, with
  // `root` as :scope.
  Element* QueryFirst(const Node& root) const;
  // Each element inside `root` that matches, in tree order.
  NodeVector QueryAll(const Node& root) const;

 private:
  explicit SelectorQuery(scoped_refptr<const CssSelectorList> list);

  scoped_refptr<const CssSelectorList> list_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SELECTOR_QUERY_H_
