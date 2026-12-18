// Copyright (C) 1999-2003 Lars Knoll (knoll@kde.org)
//               1999 Waldo Bastian (bastian@kde.org)
//               2001 Andreas Schlapbach (schlpbch@iam.unibe.ch)
//               2001-2003 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Smith (catfish.man@gmail.com)
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright (C) 2008, 2012 Apple Inc. All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_selector.cc
// Upstream: third_party/blink/renderer/core/css/css_selector_list.cc
// Upstream: third_party/blink/renderer/core/css/parser/css_selector_parser.cc

#include "mitto/css/css_selector.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/notreached.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

namespace {

using Match = CssSimpleSelector::Match;
using Pseudo = CssPseudoType;

// `identifier`, or "*" if it is empty.
void SerializeIdentifierOrAny(std::u16string_view identifier,
                              std::u16string& text) {
  if (identifier.empty()) {
    text += u'*';
  } else {
    SerializeIdentifier(identifier, text);
  }
}

// An attribute selector's empty prefix says nothing, and is left out.
void SerializeNamespacePrefixIfNeeded(const CssSimpleSelector& selector,
                                      std::u16string& text) {
  const std::optional<std::u16string>& prefix = selector.namespace_prefix;
  if (!prefix || (prefix->empty() && selector.IsAttributeSelector())) {
    return;
  }
  if (*prefix == u"*") {
    text += u'*';
  } else {
    SerializeIdentifier(*prefix, text);
  }
  text += u'|';
}

void SerializeIdentifierList(const std::vector<std::u16string>& identifiers,
                             std::u16string_view separator,
                             std::u16string& text) {
  bool is_first = true;
  for (const std::u16string& identifier : identifiers) {
    if (!is_first) {
      text += separator;
    }
    SerializeIdentifier(identifier, text);
    is_first = false;
  }
}

// https://drafts.csswg.org/css-syntax/#serializing-anb
void SerializeANPlusB(int a, int b, std::u16string& text) {
  if (a == 0) {
    text += base::NumberToString16(b);
    return;
  }
  if (a == 1) {
    text += u'n';
  } else if (a == -1) {
    text += u"-n";
  } else {
    text += base::NumberToString16(a);
    text += u'n';
  }
  if (b > 0) {
    text += u'+';
  }
  if (b != 0) {
    text += base::NumberToString16(b);
  }
}

void SerializePseudoClass(const CssSimpleSelector& selector,
                          std::u16string& text) {
  switch (selector.pseudo_type) {
    case Pseudo::kUnparsed:
      text += selector.value;
      return;
    case Pseudo::kParent:
      text += u'&';
      return;
    default:
      text += u':';
      text += selector.name;
      break;
  }
  switch (selector.pseudo_type) {
    case Pseudo::kNthChild:
    case Pseudo::kNthLastChild:
    case Pseudo::kNthOfType:
    case Pseudo::kNthLastOfType:
      text += u'(';
      SerializeANPlusB(selector.nth_a, selector.nth_b, text);
      if (selector.selector_list) {
        text += u" of ";
        text += selector.selector_list->SelectorsText();
      }
      text += u')';
      return;
    case Pseudo::kDir:
    case Pseudo::kState:
    case Pseudo::kLang:
    case Pseudo::kActiveViewTransitionType:
      text += u'(';
      SerializeIdentifierList(selector.arguments, u", ", text);
      text += u')';
      return;
    default:
      return;
  }
}

void SerializePseudoElement(const CssSimpleSelector& selector,
                            std::u16string& text) {
  text += u"::";
  SerializeIdentifier(selector.name, text);
  switch (selector.pseudo_type) {
    case Pseudo::kPart:
      text += u'(';
      SerializeIdentifierList(selector.arguments, u" ", text);
      text += u')';
      return;
    case Pseudo::kPicker:
    case Pseudo::kHighlight:
      text += u'(';
      SerializeIdentifierOrAny(selector.arguments.front(), text);
      text += u')';
      return;
    case Pseudo::kOverscrollAreaParent:
    case Pseudo::kScrollButton:
      // A keyword or "*", neither of which needs an escape.
      text += u'(';
      text += selector.arguments.front();
      text += u')';
      return;
    case Pseudo::kViewTransitionGroup:
    case Pseudo::kViewTransitionGroupChildren:
    case Pseudo::kViewTransitionImagePair:
    case Pseudo::kViewTransitionNew:
    case Pseudo::kViewTransitionOld: {
      text += u'(';
      bool first = true;
      for (const std::u16string& name_or_class : selector.arguments) {
        if (!first) {
          text += u'.';
        }
        first = false;
        SerializeIdentifierOrAny(name_or_class, text);
      }
      text += u')';
      return;
    }
    default:
      return;
  }
}

void SerializeAttributeSelector(const CssSimpleSelector& selector,
                                std::u16string& text) {
  text += u'[';
  SerializeNamespacePrefixIfNeeded(selector, text);
  SerializeIdentifier(selector.name, text);
  switch (selector.match) {
    case Match::kAttributeExact:
      text += u'=';
      break;
    case Match::kAttributeList:
      text += u"~=";
      break;
    case Match::kAttributeHyphen:
      text += u"|=";
      break;
    case Match::kAttributeBegin:
      text += u"^=";
      break;
    case Match::kAttributeEnd:
      text += u"$=";
      break;
    case Match::kAttributeContain:
      text += u"*=";
      break;
    default:
      text += u']';
      return;
  }
  SerializeString(selector.value, text);
  if (selector.attribute_case ==
      CssSimpleSelector::AttributeCase::kInsensitive) {
    text += u" i";
  } else if (selector.attribute_case ==
             CssSimpleSelector::AttributeCase::kSensitive) {
    text += u" s";
  }
  text += u']';
}

// CSSSelector::SerializeSimpleSelector().
void SerializeSimpleSelector(const CssSimpleSelector& selector,
                             std::u16string& text) {
  switch (selector.match) {
    case Match::kTag:
      if (!selector.is_implicit) {
        SerializeNamespacePrefixIfNeeded(selector, text);
        SerializeIdentifierOrAny(selector.name, text);
      }
      return;
    case Match::kId:
    case Match::kClass:
      text += selector.match == Match::kId ? u'#' : u'.';
      SerializeIdentifier(
          selector.value.empty() ? selector.name : selector.value, text);
      return;
    case Match::kAttributeSet:
    case Match::kAttributeExact:
    case Match::kAttributeList:
    case Match::kAttributeHyphen:
    case Match::kAttributeBegin:
    case Match::kAttributeEnd:
    case Match::kAttributeContain:
      SerializeAttributeSelector(selector, text);
      return;
    case Match::kPseudoClass:
      SerializePseudoClass(selector, text);
      break;
    case Match::kPseudoElement:
      SerializePseudoElement(selector, text);
      break;
  }
  // The list of :nth-child() is written with its An+B, and that of & is its
  // parent's.
  if (selector.selector_list && selector.pseudo_type != Pseudo::kParent &&
      selector.pseudo_type != Pseudo::kNthChild &&
      selector.pseudo_type != Pseudo::kNthLastChild) {
    text += u'(';
    text += selector.selector_list->SelectorsText();
    text += u')';
  }
}

// What goes before a compound of `relation`, which a relative one that starts
// its selector has no space before.
std::u16string_view CombinatorText(CssRelation relation) {
  switch (relation) {
    case CssRelation::kNone:
    case CssRelation::kRelativeDescendant:
      return u"";
    case CssRelation::kDescendant:
      return u" ";
    case CssRelation::kChild:
      return u" > ";
    case CssRelation::kDirectAdjacent:
      return u" + ";
    case CssRelation::kIndirectAdjacent:
      return u" ~ ";
    case CssRelation::kRelativeChild:
      return u"> ";
    case CssRelation::kRelativeDirectAdjacent:
      return u"+ ";
    case CssRelation::kRelativeIndirectAdjacent:
      return u"~ ";
  }
  NOTREACHED();
}

}  // namespace

CssSimpleSelector::CssSimpleSelector(Match match) : match(match) {}
CssSimpleSelector::CssSimpleSelector(const CssSimpleSelector&) = default;
CssSimpleSelector& CssSimpleSelector::operator=(const CssSimpleSelector&) =
    default;
CssSimpleSelector::CssSimpleSelector(CssSimpleSelector&&) = default;
CssSimpleSelector& CssSimpleSelector::operator=(CssSimpleSelector&&) = default;
CssSimpleSelector::~CssSimpleSelector() = default;

// static
CssSimpleSelector CssSimpleSelector::Nesting(
    scoped_refptr<const CssSelectorList> parent,
    bool is_implicit) {
  CssSimpleSelector selector(Match::kPseudoClass);
  selector.pseudo_type = CssPseudoType::kParent;
  selector.selector_list = std::move(parent);
  selector.is_implicit = is_implicit;
  return selector;
}

// static
CssSimpleSelector CssSimpleSelector::Unparsed(CssNestingType nesting_type,
                                              std::u16string text) {
  CssSimpleSelector selector(Match::kPseudoClass);
  selector.pseudo_type = CssPseudoType::kUnparsed;
  selector.unparsed_nesting_type = nesting_type;
  selector.value = std::move(text);
  return selector;
}

CssNestingType CssSimpleSelector::NestingType() const {
  switch (pseudo_type) {
    case CssPseudoType::kParent:
      return CssNestingType::kNesting;
    case CssPseudoType::kUnparsed:
      return unparsed_nesting_type;
    case CssPseudoType::kScope:
      return CssNestingType::kScope;
    default:
      return CssNestingType::kNone;
  }
}

bool CssSimpleSelector::ContainsHostPseudoClass() const {
  return IsHostPseudoClass() ||
         (selector_list &&
          std::ranges::any_of(
              selector_list->complexes, [](const CssComplexSelector& complex) {
                return std::ranges::any_of(
                    complex.compounds.back().simples,
                    &CssSimpleSelector::ContainsHostPseudoClass);
              }));
}

bool CssSimpleSelector::IsDeeplyHostPseudoClass() const {
  if ((pseudo_type == Pseudo::kIs || pseudo_type == Pseudo::kWhere ||
       pseudo_type == Pseudo::kParent) &&
      selector_list && selector_list->complexes.size() == 1) {
    return selector_list->complexes.front()
        .Subject()
        .front()
        .IsDeeplyHostPseudoClass();
  }
  return IsHostPseudoClass();
}

CssImplicitCombinator CssSimpleSelector::ImplicitCombinator() const {
  switch (pseudo_type) {
    case Pseudo::kSlotted:
      return CssImplicitCombinator::kShadowSlot;
    case Pseudo::kWebKitCustomElement:
    case Pseudo::kBlinkInternalElement:
    case Pseudo::kCue:
    case Pseudo::kDetailsContent:
    case Pseudo::kPlaceholder:
    case Pseudo::kFileSelectorButton:
    case Pseudo::kPicker:
    case Pseudo::kPermissionIcon:
    case Pseudo::kSelectListbox:
      return CssImplicitCombinator::kUaShadow;
    case Pseudo::kPart:
      return CssImplicitCombinator::kShadowPart;
    default:
      return CssImplicitCombinator::kNone;
  }
}

// CSSSelector::SpecificityForOneSelector().
uint32_t CssSimpleSelector::Specificity() const {
  switch (match) {
    case Match::kId:
      return kCssIdSpecificity;
    case Match::kPseudoClass:
      switch (pseudo_type) {
        case Pseudo::kWhere:
        case Pseudo::kRelativeAnchor:
          return 0;
        case Pseudo::kHost:
        case Pseudo::kHostContext:
        case Pseudo::kNthChild:
        case Pseudo::kNthLastChild:
          return kCssClassLikeSpecificity +
                 (selector_list ? selector_list->MaximumSpecificity() : 0);
        case Pseudo::kNot:
        case Pseudo::kIs:
        case Pseudo::kHas:
          return selector_list->MaximumSpecificity();
        case Pseudo::kParent: {
          uint32_t specificity = 0;
          if (selector_list) {
            // Those that end in a pseudo-element do not count, as they can be
            // in no parentheses:
            // https://github.com/w3c/csswg-drafts/issues/9600
            for (const CssComplexSelector& complex : selector_list->complexes) {
              if (!complex.compounds.back().HasPseudoElement()) {
                specificity = std::max(specificity, complex.Specificity());
              }
            }
          }
          return specificity;
        }
        case Pseudo::kScope:
          // https://drafts.csswg.org/css-cascade-6/#scope-effects
          return is_implicit ? 0 : kCssClassLikeSpecificity;
        default:
          return kCssClassLikeSpecificity;
      }
    case Match::kPseudoElement:
      switch (pseudo_type) {
        case Pseudo::kSlotted:
          return kCssTagSpecificity + selector_list->MaximumSpecificity();
        case Pseudo::kViewTransitionGroup:
        case Pseudo::kViewTransitionGroupChildren:
        case Pseudo::kViewTransitionImagePair:
        case Pseudo::kViewTransitionOld:
        case Pseudo::kViewTransitionNew:
        case Pseudo::kHighlight:
          // "*" alone counts for nothing.
          return arguments.size() == 1 && arguments.front().empty()
                     ? 0
                     : kCssTagSpecificity;
        default:
          return kCssTagSpecificity;
      }
    case Match::kTag:
      return name.empty() ? 0 : kCssTagSpecificity;
    case Match::kClass:
    case Match::kAttributeSet:
    case Match::kAttributeExact:
    case Match::kAttributeList:
    case Match::kAttributeHyphen:
    case Match::kAttributeBegin:
    case Match::kAttributeEnd:
    case Match::kAttributeContain:
      return kCssClassLikeSpecificity;
  }
  NOTREACHED();
}

CssCompoundSelector::CssCompoundSelector() = default;
CssCompoundSelector::CssCompoundSelector(const CssCompoundSelector&) = default;
CssCompoundSelector& CssCompoundSelector::operator=(
    const CssCompoundSelector&) = default;
CssCompoundSelector::CssCompoundSelector(CssCompoundSelector&&) = default;
CssCompoundSelector& CssCompoundSelector::operator=(CssCompoundSelector&&) =
    default;
CssCompoundSelector::~CssCompoundSelector() = default;

bool CssCompoundSelector::HasPseudoElement() const {
  return std::ranges::any_of(simples, [](const CssSimpleSelector& simple) {
    return simple.match == Match::kPseudoElement;
  });
}

size_t CssCompoundSelector::StartOfElement(size_t end) const {
  size_t start = end;
  while (start > 0) {
    --start;
    if (simples[start].ImplicitCombinator() != CssImplicitCombinator::kNone) {
      break;
    }
  }
  return start;
}

CssComplexSelector::CssComplexSelector() = default;
CssComplexSelector::CssComplexSelector(CssSimpleSelector simple) {
  compounds.emplace_back().simples.push_back(std::move(simple));
}
CssComplexSelector::CssComplexSelector(const CssComplexSelector&) = default;
CssComplexSelector& CssComplexSelector::operator=(const CssComplexSelector&) =
    default;
CssComplexSelector::CssComplexSelector(CssComplexSelector&&) = default;
CssComplexSelector& CssComplexSelector::operator=(CssComplexSelector&&) =
    default;
CssComplexSelector::~CssComplexSelector() = default;

bool CssComplexSelector::HasPseudoElement() const {
  return std::ranges::any_of(compounds, &CssCompoundSelector::HasPseudoElement);
}

CssNestingType CssComplexSelector::NestingType() const {
  CssNestingType result = CssNestingType::kNone;
  for (const CssCompoundSelector& compound : compounds) {
    for (const CssSimpleSelector& simple : compound.simples) {
      result = std::max(result, simple.NestingType());
      if (simple.selector_list && simple.pseudo_type != Pseudo::kParent) {
        result = std::max(result, simple.selector_list->NestingType());
      }
    }
  }
  return result;
}

base::span<const CssSimpleSelector> CssComplexSelector::Subject() const {
  const CssCompoundSelector& last = compounds.back();
  return base::span(last.simples)
      .subspan(last.StartOfElement(last.simples.size()));
}

// CSSSelector::Specificity(). Where a simple selector's specificity would carry
// a component past its maximum, that component stays at it and the rest of the
// simple selector's is dropped, so the order counts: Blink's, which stores
// compounds from right to left, the parts of a compound that begin at a
// pseudo-element with a combinator of its own from the last, and the simple
// selectors of a part from left to right. A functional pseudo-class's own
// specificity can carry.
uint32_t CssComplexSelector::Specificity() const {
  constexpr uint32_t kIdMask = 0xff0000;
  constexpr uint32_t kClassMask = 0x00ff00;
  constexpr uint32_t kElementMask = 0x0000ff;
  uint32_t total = 0;
  for (auto compound = compounds.rbegin(); compound != compounds.rend();
       ++compound) {
    for (size_t end = compound->simples.size(); end > 0;) {
      const size_t start = compound->StartOfElement(end);
      for (size_t i = start; i < end; ++i) {
        const uint32_t sum = total + compound->simples[i].Specificity();
        if ((sum & kIdMask) < (total & kIdMask)) {
          total |= kIdMask;
        } else if ((sum & kClassMask) < (total & kClassMask)) {
          total |= kClassMask;
        } else if ((sum & kElementMask) < (total & kElementMask)) {
          total |= kElementMask;
        } else {
          total = sum;
        }
      }
      end = start;
    }
  }
  return total;
}

std::u16string CssComplexSelector::SelectorText() const {
  std::u16string text;
  bool left_out = false;
  for (const CssCompoundSelector& compound : compounds) {
    const CssSimpleSelector& first = compound.simples.front();
    // The anchor of :has() and an implicit :scope are not written, and what
    // follows them is as a relative selector is. An implicit & is written.
    if (first.is_implicit &&
        (first.pseudo_type == CssPseudoType::kRelativeAnchor ||
         first.pseudo_type == CssPseudoType::kScope)) {
      left_out = true;
      continue;
    }
    std::u16string_view combinator = CombinatorText(compound.relation);
    if (left_out && combinator.starts_with(u' ')) {
      combinator.remove_prefix(1);
    }
    left_out = false;
    text += combinator;
    for (const CssSimpleSelector& simple : compound.simples) {
      SerializeSimpleSelector(simple, text);
    }
  }
  return text;
}

CssSelectorList::CssSelectorList() = default;
CssSelectorList::CssSelectorList(std::vector<CssComplexSelector> complexes)
    : complexes(std::move(complexes)) {}
CssSelectorList::~CssSelectorList() = default;

std::u16string CssSelectorList::SelectorsText() const {
  std::u16string text;
  for (const CssComplexSelector& complex : complexes) {
    if (&complex != &complexes.front()) {
      text += u", ";
    }
    text += complex.SelectorText();
  }
  return text;
}

uint32_t CssSelectorList::MaximumSpecificity() const {
  uint32_t specificity = 0;
  for (const CssComplexSelector& complex : complexes) {
    specificity = std::max(specificity, complex.Specificity());
  }
  return specificity;
}

CssNestingType CssSelectorList::NestingType() const {
  CssNestingType result = CssNestingType::kNone;
  for (const CssComplexSelector& complex : complexes) {
    result = std::max(result, complex.NestingType());
  }
  return result;
}

}  // namespace mitto
