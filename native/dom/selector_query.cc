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

#include "mitto/dom/selector_query.h"

#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_selector_parser.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/selector_checker.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// The runtime-enabled features of the Page that decide what parses.
CssSelectorFeatures FeaturesOfPage() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  return isolate ? CssSelectorFeatures::From(
                       bindings::PerIsolateData::From(isolate)->features())
                 : CssSelectorFeatures();
}

}  // namespace

// static
std::optional<SelectorQuery> SelectorQuery::Parse(
    const std::u16string& selectors,
    const Node& node,
    bindings::ExceptionState& exception_state) {
  if (selectors.empty()) {
    exception_state.ThrowDOMException("SyntaxError",
                                      "The provided selector is empty.");
    return std::nullopt;
  }
  std::optional<SelectorQuery> query = TryParse(selectors, node);
  if (!query) {
    exception_state.ThrowDOMException(
        "SyntaxError", base::StrCat({"'", base::UTF16ToUTF8(selectors),
                                     "' is not a valid selector."}));
  }
  return query;
}

// static
std::optional<SelectorQuery> SelectorQuery::TryParse(
    const std::u16string& selectors,
    const Node& node) {
  const Document& document = node.GetDocument();
  CssSelectorParserContext context;
  context.html_document = document.IsHTMLDocument();
  context.quirks_mode = document.InQuirksMode();
  context.features = FeaturesOfPage();
  scoped_refptr<CssSelectorList> list =
      ParseCssSelectorList(selectors, context);
  if (!list) {
    return std::nullopt;
  }
  // Blink's SelectorQuery leaves out each selector with a pseudo-element.
  std::erase_if(list->complexes, [](const CssComplexSelector& complex) {
    return complex.HasPseudoElement();
  });
  return SelectorQuery(std::move(list));
}

SelectorQuery::SelectorQuery(scoped_refptr<const CssSelectorList> list)
    : list_(std::move(list)) {}

SelectorQuery::SelectorQuery(SelectorQuery&&) = default;
SelectorQuery& SelectorQuery::operator=(SelectorQuery&&) = default;
SelectorQuery::~SelectorQuery() = default;

bool SelectorQuery::Matches(const Element& element) const {
  return SelectorChecker(&element).MatchesList(*list_, element);
}

Element* SelectorQuery::Closest(const Element& element) const {
  const SelectorChecker checker(&element);
  for (Element* ancestor = const_cast<Element*>(&element); ancestor;
       ancestor = ancestor->ParentElement()) {
    if (checker.MatchesList(*list_, *ancestor)) {
      return ancestor;
    }
  }
  return nullptr;
}

Element* SelectorQuery::QueryFirst(const Node& root) const {
  if (list_->complexes.empty()) {
    return nullptr;
  }
  const SelectorChecker checker(&root);
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (node->IsElementNode() &&
        checker.MatchesList(*list_, static_cast<Element&>(*node))) {
      return static_cast<Element*>(node);
    }
  }
  return nullptr;
}

NodeVector SelectorQuery::QueryAll(const Node& root) const {
  NodeVector result;
  if (list_->complexes.empty()) {
    return result;
  }
  const SelectorChecker checker(&root);
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (node->IsElementNode() &&
        checker.MatchesList(*list_, static_cast<Element&>(*node))) {
      result.emplace_back(node);
    }
  }
  return result;
}

}  // namespace mitto
