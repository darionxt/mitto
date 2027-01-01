// Copyright 2025 The Chromium Authors
// Copyright 2025 Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/css_pseudo_element.h"

#include <stddef.h>

#include <vector>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_css_pseudo_element.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_selector_parser.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/style/css_pseudo_id.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

CSSPseudoElement::CSSPseudoElement(mitto::Element& element,
                                   bindings::ScriptWrappable& parent,
                                   PseudoId pseudo_id,
                                   std::u16string_view argument)
    : pseudo_id_(pseudo_id),
      argument_(argument),
      element_(&element),
      parent_(&parent) {}

CSSPseudoElement::~CSSPseudoElement() = default;

const bindings::WrapperTypeInfo* CSSPseudoElement::GetWrapperTypeInfo() const {
  return &bindings::V8CSSPseudoElement::kWrapperTypeInfo;
}

void CSSPseudoElement::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(element_);
  visitor->Trace(parent_);
  visitor->Trace(css_pseudo_elements_);
}

std::u16string CSSPseudoElement::Type() const {
  return std::u16string(PseudoElementTagName(pseudo_id_));
}

mitto::Element* CSSPseudoElement::Element() const {
  return element_.Get();
}

bindings::ScriptWrappable* CSSPseudoElement::Parent() const {
  return parent_.Get();
}

CSSPseudoElement* CSSPseudoElement::Pseudo(const std::u16string& type) {
  const auto [pseudo_id, argument] = ParseType(type);
  return Pseudo(pseudo_id, argument);
}

CSSPseudoElement* CSSPseudoElement::Pseudo(PseudoId pseudo_id,
                                           std::u16string_view argument) {
  if (!IsSupported(pseudo_id)) {
    return nullptr;
  }
  if (IsTransitionPseudoElement(pseudo_id) &&
      ViewTransitionParentOf(pseudo_id, argument) !=
          std::pair(pseudo_id_, argument_)) {
    return nullptr;
  }
  return FindOrCreate(css_pseudo_elements_, *element_, *this, pseudo_id,
                      argument);
}

// static
CSSPseudoElement* CSSPseudoElement::From(PseudoElement& pseudo_element) {
  // The pseudo-elements that it is in, from the innermost to the outermost. No
  // view transition has any here, so none has a name.
  std::vector<PseudoId> chain;
  Node* node = &pseudo_element;
  while (node->GetPseudoId() != kPseudoIdNone) {
    if (!IsSupported(node->GetPseudoId())) {
      return nullptr;
    }
    chain.push_back(node->GetPseudoId());
    node = node->BoxState().parent.Get();
    CHECK(node);
  }
  if (!node->IsConnected()) {
    return nullptr;
  }
  CSSPseudoElement* css_pseudo =
      static_cast<mitto::Element*>(node)->EnsureCSSPseudoElement(chain.back(),
                                                                 u"");
  for (size_t i = chain.size() - 1; css_pseudo && i > 0; --i) {
    css_pseudo = css_pseudo->Pseudo(chain[i - 1], u"");
  }
  return css_pseudo;
}

// static
std::pair<PseudoId, std::u16string> CSSPseudoElement::ParseType(
    std::u16string_view type) {
  const std::pair<PseudoId, std::u16string> none(kPseudoIdNone, u"");
  // What a document in standards mode has, whatever the element's is.
  CssSelectorParserContext context;
  context.features = CssSelectorFeatures::From(
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features());
  const scoped_refptr<const CssSelectorList> list =
      ParseCssSelectorList(type, context);
  if (!list || list->complexes.size() != 1 ||
      list->complexes.front().compounds.size() != 1 ||
      list->complexes.front().compounds.front().simples.size() != 1) {
    return none;
  }
  const CssSimpleSelector& selector =
      list->complexes.front().compounds.front().simples.front();
  const PseudoId pseudo_id = PseudoIdOfSelector(selector.pseudo_type);
  if (!IsTransitionPseudoElement(pseudo_id) ||
      pseudo_id == kPseudoIdViewTransition) {
    return {pseudo_id, u""};
  }
  // One name, and not "*".
  if (selector.arguments.size() != 1 || selector.arguments.front().empty()) {
    return none;
  }
  return {pseudo_id, selector.arguments.front()};
}

// static
bool CSSPseudoElement::IsSupported(PseudoId pseudo_id) {
  switch (pseudo_id) {
    case kPseudoIdBefore:
    case kPseudoIdAfter:
    case kPseudoIdMarker:
    case kPseudoIdScrollMarker:
    case kPseudoIdBackdrop:
    case kPseudoIdViewTransition:
    case kPseudoIdViewTransitionGroup:
    case kPseudoIdViewTransitionImagePair:
    case kPseudoIdViewTransitionOld:
    case kPseudoIdViewTransitionNew:
      return true;
    // kPseudoIdScrollButton has one with CSSPseudoElementScrollButton alone,
    // which is experimental.
    default:
      return false;
  }
}

// static
std::pair<PseudoId, std::u16string> CSSPseudoElement::ViewTransitionParentOf(
    PseudoId pseudo_id,
    std::u16string_view argument) {
  switch (pseudo_id) {
    case kPseudoIdViewTransitionGroup:
      return {kPseudoIdViewTransition, u""};
    case kPseudoIdViewTransitionImagePair:
      return {kPseudoIdViewTransitionGroup, std::u16string(argument)};
    case kPseudoIdViewTransitionOld:
    case kPseudoIdViewTransitionNew:
      return {kPseudoIdViewTransitionImagePair, std::u16string(argument)};
    default:
      return {kPseudoIdNone, u""};
  }
}

// static
CSSPseudoElement* CSSPseudoElement::FindOrCreate(
    Cache& cache,
    mitto::Element& element,
    bindings::ScriptWrappable& parent,
    PseudoId pseudo_id,
    std::u16string_view argument) {
  for (size_t i = 0; i < cache.size(); ++i) {
    CSSPseudoElement* const cached = cache[i];
    if (cached && cached->pseudo_id_ == pseudo_id &&
        cached->argument_ == argument) {
      return cached;
    }
  }
  // Those that the collector has taken read as null.
  cache.EraseIf([](const CSSPseudoElement* cached) { return !cached; });
  auto* const created = bindings::MakeGarbageCollected<CSSPseudoElement>(
      element, parent, pseudo_id, argument);
  cache.push_back(created);
  return created;
}

}  // namespace mitto
