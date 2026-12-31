// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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
// Copyright 2021 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/selector_checker.h"

#include <algorithm>
#include <limits>
#include <string>
#include <string_view>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/custom_state_set.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_view_transitions.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_internals.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/part_names.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/view_transition_run.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_pseudo_id.h"

namespace mitto {

namespace {

using Match = CssSimpleSelector::Match;
using Pseudo = CssPseudoType;

bool IsHTMLSpace(char16_t c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

bool EqualsInCase(std::u16string_view a,
                  std::u16string_view b,
                  bool case_insensitive) {
  return case_insensitive ? base::EqualsCaseInsensitiveASCII(a, b) : a == b;
}

// Whether the HTML Standard has the values of an attribute of this name
// match in any case in an HTML document, in its "case-sensitivity of
// selectors", as Blink's HTMLDocument::IsCaseSensitiveAttribute() lists
// them for a selector that says nothing of a namespace.
bool IsLegacyCaseInsensitiveAttribute(std::u16string_view name) {
  constexpr std::u16string_view kNames[] = {
      u"accept",    u"accept-charset", u"align",     u"alink",    u"axis",
      u"bgcolor",   u"charset",        u"checked",   u"clear",    u"codetype",
      u"color",     u"compact",        u"declare",   u"defer",    u"dir",
      u"direction", u"disabled",       u"enctype",   u"face",     u"frame",
      u"hreflang",  u"http-equiv",     u"lang",      u"language", u"link",
      u"media",     u"method",         u"multiple",  u"nohref",   u"noresize",
      u"noshade",   u"nowrap",         u"readonly",  u"rel",      u"rev",
      u"rules",     u"scope",          u"scrolling", u"selected", u"shape",
      u"target",    u"text",           u"type",      u"valign",   u"valuetype",
      u"vlink"};
  return std::find(std::begin(kNames), std::end(kNames), name) !=
         std::end(kNames);
}

bool ClassListContains(std::u16string_view classes,
                       std::u16string_view name,
                       bool case_insensitive) {
  size_t start = 0;
  while (start < classes.size()) {
    while (start < classes.size() && IsHTMLSpace(classes[start])) {
      ++start;
    }
    size_t end = start;
    while (end < classes.size() && !IsHTMLSpace(classes[end])) {
      ++end;
    }
    if (end > start && EqualsInCase(classes.substr(start, end - start), name,
                                    case_insensitive)) {
      return true;
    }
    start = end;
  }
  return false;
}

// Blink's MatchesTagName() and MatchesUniversalTagName(): a name in an HTML
// document was put in lower case when it was parsed, and a foreign element
// there, such as SVG's foreignObject, matches it in any ASCII case.
bool MatchesTag(const CssSimpleSelector& selector, const Element& element) {
  if (!selector.name.empty() && selector.name != element.LocalName()) {
    if (element.IsHTMLElement() || !element.GetDocument().IsHTMLDocument() ||
        !base::EqualsCaseInsensitiveASCII(selector.name, element.LocalName())) {
      return false;
    }
  }
  switch (selector.name_space) {
    case CssSimpleSelector::Namespace::kAny:
      return true;
    case CssSimpleSelector::Namespace::kNone:
      return !element.NamespaceURI().has_value();
    case CssSimpleSelector::Namespace::kUri:
      return element.NamespaceURI() == selector.namespace_uri->data;
  }
  NOTREACHED();
}

// Blink's AttributeValueMatches().
bool AttributeValueMatches(std::u16string_view value,
                           Match match,
                           std::u16string_view selector_value,
                           bool case_insensitive) {
  switch (match) {
    case Match::kAttributeExact:
      return EqualsInCase(value, selector_value, case_insensitive);
    case Match::kAttributeSet:
      return true;
    case Match::kAttributeList:
      if (selector_value.empty() ||
          std::any_of(selector_value.begin(), selector_value.end(),
                      IsHTMLSpace)) {
        return false;
      }
      return ClassListContains(value, selector_value, case_insensitive);
    case Match::kAttributeContain:
      if (selector_value.empty() || value.size() < selector_value.size()) {
        return false;
      }
      for (size_t i = 0; i + selector_value.size() <= value.size(); ++i) {
        if (EqualsInCase(value.substr(i, selector_value.size()), selector_value,
                         case_insensitive)) {
          return true;
        }
      }
      return false;
    case Match::kAttributeBegin:
      return !selector_value.empty() && value.size() >= selector_value.size() &&
             EqualsInCase(value.substr(0, selector_value.size()),
                          selector_value, case_insensitive);
    case Match::kAttributeEnd:
      return !selector_value.empty() && value.size() >= selector_value.size() &&
             EqualsInCase(value.substr(value.size() - selector_value.size()),
                          selector_value, case_insensitive);
    case Match::kAttributeHyphen:
      if (value.size() < selector_value.size() ||
          !EqualsInCase(value.substr(0, selector_value.size()), selector_value,
                        case_insensitive)) {
        return false;
      }
      return value.size() == selector_value.size() ||
             value[selector_value.size()] == '-';
    default:
      NOTREACHED();
  }
}

// Blink's AnyAttributeMatches(). An attribute of a foreign element in an
// HTML document matches a name in any ASCII case, since the name was put in
// lower case when it was parsed.
bool AnyAttributeMatches(const CssSimpleSelector& selector,
                         const Element& element) {
  const bool in_html_document = element.GetDocument().IsHTMLDocument();
  bool case_insensitive = false;
  switch (selector.attribute_case) {
    case CssSimpleSelector::AttributeCase::kInsensitive:
      case_insensitive = true;
      break;
    case CssSimpleSelector::AttributeCase::kSensitive:
      break;
    case CssSimpleSelector::AttributeCase::kDefault:
      case_insensitive = element.IsHTMLElement() && in_html_document &&
                         !selector.namespace_prefix &&
                         IsLegacyCaseInsensitiveAttribute(selector.name);
      break;
  }
  const bool any_namespace =
      selector.name_space == CssSimpleSelector::Namespace::kAny;
  element.SynchronizeAttribute(selector.name);
  for (const Element::Attribute& attribute :
       element.AttributesWithoutUpdate()) {
    const QualifiedName& name = attribute.name;
    const bool namespace_matches =
        any_namespace ||
        (selector.name_space == CssSimpleSelector::Namespace::kUri
             ? name.namespace_uri == selector.namespace_uri->data
             : !name.namespace_uri);
    if (!namespace_matches || name.local_name != selector.name) {
      if (element.IsHTMLElement() || !in_html_document || !namespace_matches ||
          !base::EqualsCaseInsensitiveASCII(name.local_name, selector.name)) {
        continue;
      }
    }
    if (AttributeValueMatches(attribute.value, selector.match, selector.value,
                              case_insensitive)) {
      return true;
    }
    if (!any_namespace) {
      return false;
    }
  }
  return false;
}

bool HasSameTag(const Element& a, const Element& b) {
  return a.LocalName() == b.LocalName() && a.NamespaceURI() == b.NamespaceURI();
}

// Blink's CSSSelector::MatchNth().
bool MatchNth(int nth_a, int nth_b, unsigned count) {
  constexpr int kMaxValue = std::numeric_limits<int>::max() / 2;
  constexpr int kMinValue = std::numeric_limits<int>::min() / 2;
  if (count > static_cast<unsigned>(kMaxValue) || nth_a > kMaxValue ||
      nth_a < kMinValue || nth_b > kMaxValue || nth_b < kMinValue) {
    return false;
  }
  const int current = static_cast<int>(count);
  if (nth_a == 0) {
    return current == nth_b;
  }
  if (nth_a > 0) {
    return current >= nth_b && (current - nth_b) % nth_a == 0;
  }
  return current <= nth_b && (nth_b - current) % (-nth_a) == 0;
}

bool IsEmpty(const Element& element) {
  for (const Node* child = element.FirstChild(); child;
       child = child->NextSibling()) {
    if (child->IsElementNode()) {
      return false;
    }
    // A text child that is not empty, even of whitespace alone, makes it not
    // empty, as in Chrome 157.
    if (child->IsTextNode() &&
        !static_cast<const CharacterData*>(child)->Data().empty()) {
      return false;
    }
  }
  return true;
}

// Blink's IsValidBCP47Value() for a language tag, which has no wildcards.
bool IsValidLanguageTag(std::u16string_view value) {
  if (value.empty()) {
    return false;
  }
  bool first = true;
  size_t position = 0;
  while (position < value.size()) {
    const size_t start = position;
    while (position < value.size() && value[position] != '-') {
      ++position;
    }
    const size_t length = position - start;
    if (length == 0 || length > 8) {
      return false;
    }
    for (size_t i = start; i < position; ++i) {
      if (first ? !base::IsAsciiAlpha(value[i])
                : !base::IsAsciiAlphaNumeric(value[i])) {
        return false;
      }
    }
    first = false;
    if (position < value.size()) {
      ++position;
      if (position == value.size()) {
        return false;
      }
    }
  }
  return true;
}

// :lang() without CSSLangExtendedRanges, which Chrome's stable set lacks:
// the language starts with the argument, in any ASCII case, followed by its
// end or "-".
bool MatchesLang(const Element& element, const CssSimpleSelector& selector) {
  const std::u16string language =
      pseudo_class_state::InheritedLanguage(element);
  if (!language.empty() && !IsValidLanguageTag(language)) {
    return false;
  }
  for (const std::u16string& argument : selector.arguments) {
    if (language.empty() || language.size() < argument.size() ||
        !base::EqualsCaseInsensitiveASCII(
            std::u16string_view(language).substr(0, argument.size()),
            argument)) {
      continue;
    }
    if (language.size() == argument.size() ||
        language[argument.size()] == '-') {
      return true;
    }
  }
  return false;
}

// `goes_by_text` as pseudo_class_state::IsRightToLeft() makes it.
bool MatchesDir(const Element& element,
                const CssSimpleSelector& selector,
                bool& goes_by_text) {
  if (selector.arguments.empty()) {
    return false;
  }
  const std::u16string& argument = selector.arguments.front();
  if (base::EqualsCaseInsensitiveASCII(argument, u"ltr")) {
    return !pseudo_class_state::IsRightToLeft(element, goes_by_text);
  }
  if (base::EqualsCaseInsensitiveASCII(argument, u"rtl")) {
    return pseudo_class_state::IsRightToLeft(element, goes_by_text);
  }
  return false;
}

// Whether `selector` names `pseudo_id`, a pseudo-element of `target`.
bool NamesPseudoElement(const CssSimpleSelector& selector,
                        PseudoId pseudo_id,
                        const StyleTarget& target) {
  const PseudoId named = PseudoIdOfSelector(selector.pseudo_type);
  switch (pseudo_id) {
    case kPseudoIdScrollButtonBlockStart:
    case kPseudoIdScrollButtonBlockEnd:
    case kPseudoIdScrollButtonInlineStart:
    case kPseudoIdScrollButtonInlineEnd: {
      if (named != kPseudoIdScrollButton) {
        return false;
      }
      const PseudoId button = PseudoIdOfScrollButton(
          selector.arguments.front(), target.scroll_container_style);
      return button == kPseudoIdScrollButton || button == pseudo_id;
    }
    case kPseudoIdScrollMarkerGroupBefore:
    case kPseudoIdScrollMarkerGroupAfter:
      return named == kPseudoIdScrollMarkerGroup;
    default:
      break;
  }
  if (named != pseudo_id) {
    return false;
  }
  if (!PseudoElementHasArguments(pseudo_id)) {
    return true;
  }
  const std::u16string& name = selector.arguments.front();
  return (name.empty() || name == target.pseudo_argument) &&
         std::ranges::all_of(base::span(selector.arguments).subspan(1u),
                             [&target](const std::u16string& class_name) {
                               return std::ranges::contains(
                                   target.view_transition_classes, class_name);
                             });
}

// The pseudo-elements that an element does not learn of from its own rules:
// the parts of a scrollbar, and those of a view transition, which have styles
// but no boxes.
bool MatchesOnlyIfAskedFor(PseudoId pseudo_id) {
  switch (pseudo_id) {
    case kPseudoIdScrollbarButton:
    case kPseudoIdScrollbarCorner:
    case kPseudoIdScrollbarThumb:
    case kPseudoIdScrollbarTrack:
    case kPseudoIdScrollbarTrackPiece:
    case kPseudoIdOverscrollAreaParent:
      return true;
    default:
      return IsTransitionPseudoElement(pseudo_id);
  }
}

// CheckScrollbarPseudoClass() for the whole scrollbar, which :start and its kin
// never match, as they are about its buttons and its track.
bool MatchesScrollbar(const CssSimpleSelector& simple,
                      const ScrollbarState& scrollbar) {
  if (simple.match != Match::kPseudoClass) {
    return false;
  }
  switch (simple.pseudo_type) {
    case Pseudo::kNot:
      return std::ranges::none_of(
          simple.selector_list->complexes,
          [&scrollbar](const CssComplexSelector& complex) {
            return complex.compounds.size() == 1 &&
                   std::ranges::all_of(
                       complex.compounds.front().simples,
                       [&scrollbar](const CssSimpleSelector& nested) {
                         return MatchesScrollbar(nested, scrollbar);
                       });
          });
    case Pseudo::kEnabled:
      return scrollbar.is_enabled;
    case Pseudo::kDisabled:
      return !scrollbar.is_enabled;
    case Pseudo::kHorizontal:
      return scrollbar.is_horizontal;
    case Pseudo::kVertical:
      return !scrollbar.is_horizontal;
    case Pseudo::kCornerPresent:
      return scrollbar.is_corner_visible;
    default:
      return false;
  }
}

// FrameSelection::FrameIsFocusedAndActive() of the frame that shows the
// element's document: the page is active, so whether that frame has the
// focus, which the top-level one has until something moves it.
bool IsFrameFocused(const Element& element) {
  Frame* const frame = element.GetDocument().GetFrame();
  if (!frame) {
    return false;
  }
  const FocusController* const focus = frame->ExistingFocusController();
  return focus ? focus->FrameIsFocused(*frame) : !frame->Parent();
}

// SelectorChecker::MatchesFocusPseudoClass() and
// MatchesFocusVisiblePseudoClass(), for an element and not a pseudo-element.
bool MatchesFocusPseudoClass(const Element& element) {
  return element.IsFocused() && IsFrameFocused(element);
}

bool MatchesFocusVisiblePseudoClass(const Element& element) {
  if (!element.IsFocused() || !IsFrameFocused(element)) {
    return false;
  }
  // Not a host that the focus is inside the shadow tree of, unless that is the
  // user agent's.
  const Document& document = element.GetDocument();
  if (document.FocusedElement() != &element && element.AuthorShadowRoot()) {
    return false;
  }
  // The accessibility setting that always shows the focus is off, and the
  // options of focus() decide where they say.
  if (const bindings::FocusOptions* const options = document.GetFocusOptions();
      options && options->focus_visible.has_value()) {
    return *options->focus_visible;
  }
  // FrameIsFocusedAndActive() holds here.
  return element.MayTriggerVirtualKeyboard() ||
         document.LastFocusType() != FocusType::kMouse ||
         document.HadKeyboardEvent();
}

}  // namespace

PseudoId PseudoIdOfScrollButton(std::u16string_view direction,
                                const ComputedStyle* style) {
  static constexpr struct {
    std::u16string_view name;
    PseudoId pseudo_id;
  } kLogical[] = {
      {u"block-start", kPseudoIdScrollButtonBlockStart},
      {u"block-end", kPseudoIdScrollButtonBlockEnd},
      {u"inline-start", kPseudoIdScrollButtonInlineStart},
      {u"inline-end", kPseudoIdScrollButtonInlineEnd},
  };
  for (const auto& [name, pseudo_id] : kLogical) {
    if (base::EqualsCaseInsensitiveASCII(direction, name)) {
      return pseudo_id;
    }
  }
  if (direction == u"*") {
    return kPseudoIdScrollButton;
  }
  const WritingMode writing_mode =
      style ? style->GetWritingMode() : WritingMode::kHorizontalTb;
  const bool is_ltr = !style || IsLtr(style->Direction());
  const bool is_horizontal =
      base::EqualsCaseInsensitiveASCII(direction, u"left") ||
      base::EqualsCaseInsensitiveASCII(direction, u"right");
  // Whether it is to the left or up.
  const bool is_before = base::EqualsCaseInsensitiveASCII(direction, u"left") ||
                         base::EqualsCaseInsensitiveASCII(direction, u"up");
  if (is_horizontal != IsHorizontalWritingMode(writing_mode)) {
    return is_before != IsFlippedBlocksWritingMode(writing_mode)
               ? kPseudoIdScrollButtonBlockStart
               : kPseudoIdScrollButtonBlockEnd;
  }
  // Lines go up in sideways-lr where they go down in the others.
  const bool starts_before =
      is_ltr != (writing_mode == WritingMode::kSidewaysLr);
  return is_before == starts_before ? kPseudoIdScrollButtonInlineStart
                                    : kPseudoIdScrollButtonInlineEnd;
}

SelectorChecker::SelectorChecker(const Node* scope)
    : SelectorChecker(Mode::kQuery, scope, scope, nullptr) {}

SelectorChecker::SelectorChecker(Mode mode,
                                 const Node* tree_root,
                                 const Node* scope,
                                 const PartNames* part_names)
    : mode_(mode),
      tree_root_(tree_root),
      scope_(scope),
      shadow_host_(tree_root ? tree_root->OwnerShadowHost() : nullptr),
      part_names_(part_names) {}

// static
SelectorChecker SelectorChecker::ForStyle(const Node* tree_root,
                                          const PartNames* part_names) {
  return SelectorChecker(Mode::kStyle, tree_root, tree_root, part_names);
}

SelectorChecker SelectorChecker::WithScope(const Node* scope) const {
  return SelectorChecker(mode_, tree_root_, scope, part_names_);
}

const Element* SelectorChecker::ParentForMatching(
    const Element& element) const {
  // A sheet of the user agent does not leave the shadow tree that an element is
  // in, and one of the document does, as for what ::part() finds.
  if (!tree_root_) {
    return element.ParentElement();
  }
  if (&element == shadow_host_) {
    return nullptr;
  }
  return element.ParentOrShadowHostElement();
}

const Element* SelectorChecker::PreviousSiblingForMatching(
    const Element& element) const {
  return &element == shadow_host_ ? nullptr : element.PreviousElementSibling();
}

bool SelectorChecker::MatchesList(const CssSelectorList& list,
                                  const Element& element) const {
  return std::any_of(list.complexes.begin(), list.complexes.end(),
                     [this, &element](const CssComplexSelector& complex) {
                       return Matches(complex, element);
                     });
}

bool SelectorChecker::Matches(const CssComplexSelector& complex,
                              const Element& element) const {
  if (complex.compounds.empty()) {
    return false;
  }
  return MatchSelector({.complex = &complex,
                        .index = complex.compounds.size() - 1,
                        .end = complex.compounds.back().simples.size(),
                        .element = &element}) == MatchStatus::kMatches;
}

bool SelectorChecker::MatchesForStyle(const CssComplexSelector& complex,
                                      const StyleTarget& target,
                                      StyleMatch& match) const {
  DCHECK(mode_ == Mode::kStyle);
  match = StyleMatch();
  if (complex.compounds.empty()) {
    return false;
  }
  return MatchSelector({.complex = &complex,
                        .index = complex.compounds.size() - 1,
                        .end = complex.compounds.back().simples.size(),
                        .element = target.element,
                        .target = &target,
                        .match = &match}) == MatchStatus::kMatches;
}

SelectorChecker::MatchStatus SelectorChecker::MatchSelector(
    const Context& context) const {
  const CssCompoundSelector& compound =
      context.complex->compounds[context.index];
  const size_t start = compound.StartOfElement(context.end);
  const base::span<const CssSimpleSelector> simples =
      base::span(compound.simples).subspan(start, context.end - start);
  const CssImplicitCombinator combinator =
      simples.empty() ? CssImplicitCombinator::kNone
                      : simples.front().ImplicitCombinator();

  if (context.target) {
    bool ends_here = false;
    const MatchStatus status = MatchTarget(simples, context, ends_here);
    if (status != MatchStatus::kMatches || ends_here) {
      return status;
    }
  } else if (simples.empty()) {
    // The "*" that stands before a pseudo-element with a combinator.
    if (context.element == shadow_host_) {
      return MatchStatus::kFailsLocally;
    }
  } else if (!std::ranges::all_of(
                 simples, [this, &context](const CssSimpleSelector& simple) {
                   return MatchesSimple(simple, context);
                 })) {
    return MatchStatus::kFailsLocally;
  }

  Context next = context;
  next.target = nullptr;
  next.match = nullptr;
  if (combinator != CssImplicitCombinator::kNone) {
    if (combinator == CssImplicitCombinator::kUaShadow) {
      // Only the target is in such a tree.
      next.element = context.target->shadow_host;
    }
    next.end = start;
    return MatchForImplicitCombinator(combinator, next);
  }
  if (context.index == 0) {
    return MatchStatus::kMatches;
  }
  next.index = context.index - 1;
  next.end = context.complex->compounds[next.index].simples.size();
  return MatchForRelation(next);
}

// Matches `context.element`, which the compound after the context's matches,
// for the relation between the two.
SelectorChecker::MatchStatus SelectorChecker::MatchForRelation(
    const Context& context) const {
  Context next = context;
  switch (context.complex->compounds[context.index + 1].relation) {
    case CssRelation::kDescendant:
    case CssRelation::kRelativeDescendant:
      for (next.element = ParentForMatching(*context.element); next.element;
           next.element = ParentForMatching(*next.element)) {
        const MatchStatus status = MatchSelector(next);
        if (status == MatchStatus::kMatches ||
            status == MatchStatus::kFailsCompletely) {
          return status;
        }
      }
      return MatchStatus::kFailsCompletely;
    case CssRelation::kChild:
    case CssRelation::kRelativeChild: {
      next.element = ParentForMatching(*context.element);
      if (!next.element) {
        return MatchStatus::kFailsCompletely;
      }
      const MatchStatus status = MatchSelector(next);
      // If .b's parent is not .a in ".a > .b ~ .c", no other sibling of .c
      // has a parent that is.
      return status == MatchStatus::kFailsLocally
                 ? MatchStatus::kFailsAllSiblings
                 : status;
    }
    case CssRelation::kDirectAdjacent:
    case CssRelation::kRelativeDirectAdjacent:
      next.element = PreviousSiblingForMatching(*context.element);
      if (!next.element) {
        return MatchStatus::kFailsAllSiblings;
      }
      return MatchSelector(next);
    case CssRelation::kIndirectAdjacent:
    case CssRelation::kRelativeIndirectAdjacent:
      for (next.element = PreviousSiblingForMatching(*context.element);
           next.element;
           next.element = PreviousSiblingForMatching(*next.element)) {
        const MatchStatus status = MatchSelector(next);
        if (status != MatchStatus::kFailsLocally) {
          return status;
        }
      }
      return MatchStatus::kFailsAllSiblings;
    case CssRelation::kNone:
      return MatchStatus::kFailsCompletely;
  }
  NOTREACHED();
}

SelectorChecker::MatchStatus SelectorChecker::MatchForImplicitCombinator(
    CssImplicitCombinator combinator,
    const Context& context) const {
  const auto root_of = [](const Element& element) -> const Node* {
    const ShadowRoot* const root = element.ContainingShadowRoot();
    return root ? static_cast<const Node*>(root) : &element.GetDocument();
  };
  Context next = context;
  switch (combinator) {
    case CssImplicitCombinator::kUaShadow: {
      // The host of the user agent's shadow tree is in the rules' tree, unless
      // it is a part or is assigned there.
      const bool reaches_other_tree = std::ranges::any_of(
          base::span(context.complex->compounds[context.index].simples)
              .first(context.end),
          [](const CssSimpleSelector& simple) {
            return simple.ImplicitCombinator() != CssImplicitCombinator::kNone;
          });
      if (tree_root_ && !reaches_other_tree &&
          root_of(*next.element) != tree_root_) {
        return MatchStatus::kFailsCompletely;
      }
      return MatchSelector(next);
    }
    case CssImplicitCombinator::kShadowSlot: {
      const auto is_active_slot = [](const Element& element) {
        return element.HasHTMLTagName(u"slot") &&
               static_cast<const HTMLSlotElement&>(element)
                   .SupportsAssignment();
      };
      if (is_active_slot(*context.element)) {
        return MatchStatus::kFailsCompletely;
      }
      // FindSlotElementInScope().
      const HTMLSlotElement* slot = slot_assignment::FindSlot(*context.element);
      while (slot && tree_root_ && root_of(*slot) != tree_root_) {
        slot = slot_assignment::FindSlot(*slot);
      }
      if (!slot) {
        return MatchStatus::kFailsCompletely;
      }
      next.element = slot;
      return MatchSelector(next);
    }
    case CssImplicitCombinator::kShadowPart: {
      // Up to the host that is in the rules' tree, or to the host of that tree
      // if :host is what shows its part.
      const base::span<const CssSimpleSelector> before =
          base::span(context.complex->compounds[context.index].simples)
              .first(context.end);
      const Node* root = tree_root_;
      if (root && shadow_host_ && !before.empty() &&
          before.front().IsDeeplyHostPseudoClass() &&
          root_of(*context.element) == root) {
        root = root_of(*shadow_host_);
      }
      do {
        next.element = next.element->OwnerShadowHost();
        if (!next.element) {
          return MatchStatus::kFailsCompletely;
        }
      } while (root_of(*next.element) != root);
      return MatchSelector(next);
    }
    case CssImplicitCombinator::kNone:
      break;
  }
  NOTREACHED();
}

SelectorChecker::MatchStatus SelectorChecker::MatchTarget(
    base::span<const CssSimpleSelector> simples,
    const Context& context,
    bool& ends_here) const {
  const StyleTarget& target = *context.target;
  // How many of the target's pseudo-elements the selector has named.
  size_t named = 0;
  Context simple_context = context;
  for (size_t i = 0; i < simples.size(); ++i) {
    const CssSimpleSelector& simple = simples[i];
    if (simple.match != Match::kPseudoElement) {
      if (named && target.scrollbar
              ? !MatchesScrollbar(simple, *target.scrollbar)
              : !MatchesSimple(simple, simple_context)) {
        return MatchStatus::kFailsLocally;
      }
      continue;
    }
    if (simple.ImplicitCombinator() != CssImplicitCombinator::kNone) {
      if (!CheckPseudoElement(simple, context)) {
        return MatchStatus::kFailsLocally;
      }
      continue;
    }
    if (named < target.pseudo_elements.size()) {
      if (!NamesPseudoElement(simple, target.pseudo_elements[named], target)) {
        return MatchStatus::kFailsCompletely;
      }
      simple_context.pseudo_id = target.pseudo_elements[named];
      ++named;
      continue;
    }

    // One of the target, which a rule can name only one of beyond it.
    const PseudoId pseudo_id = PseudoIdOfSelector(simple.pseudo_type);
    if (context.match->dynamic_pseudo != kPseudoIdNone ||
        MatchesOnlyIfAskedFor(pseudo_id)) {
      return MatchStatus::kFailsCompletely;
    }
    context.match->dynamic_pseudo = pseudo_id;
    if (pseudo_id == kPseudoIdHighlight) {
      context.match->highlight_name = &simple.arguments.front();
    }
    if (i + 1 < simples.size() && target.pseudo_elements.empty()) {
      // Blink looks no further than at the first pseudo-element of an element:
      // all that it keeps of the rule is that there may be style for it. A
      // selector after ::-webkit-scrollbar is about a part of it.
      ends_here = true;
      return pseudo_id == kPseudoIdScrollbar ? MatchStatus::kFailsCompletely
                                             : MatchStatus::kMatches;
    }
  }
  return named == target.pseudo_elements.size() ? MatchStatus::kMatches
                                                : MatchStatus::kFailsCompletely;
}

bool SelectorChecker::MatchesSimple(const CssSimpleSelector& simple,
                                    const Context& context) const {
  // The host is featureless in the context of its shadow tree: a compound
  // matches it only as Blink's MatchesShadowHostInComplexSelector() says.
  if (context.element == shadow_host_ && shadow_host_ &&
      simple.match != Match::kPseudoElement) {
    return MatchHostSimple(simple, context) == HostMatch::kMatches;
  }
  return CheckOne(simple, context);
}

SelectorChecker::HostMatch SelectorChecker::MatchHostCompound(
    const CssCompoundSelector& compound,
    const Context& context) const {
  // Every simple selector must match, and one that the host cannot be asked
  // about makes the compound false, even negated.
  HostMatch match = HostMatch::kMatches;
  for (const CssSimpleSelector& simple : compound.simples) {
    switch (MatchHostSimple(simple, context)) {
      case HostMatch::kMatches:
        break;
      case HostMatch::kFails:
        match = HostMatch::kFails;
        break;
      case HostMatch::kUnknown:
        return HostMatch::kUnknown;
    }
  }
  return match;
}

SelectorChecker::HostMatch SelectorChecker::MatchHostInList(
    const CssSelectorList& list,
    const Context& context) const {
  // Blink's MatchesShadowHostInList(): a complex selector with a combinator
  // left of the host is unknown.
  HostMatch match = HostMatch::kUnknown;
  for (const CssComplexSelector& complex : list.complexes) {
    if (complex.compounds.size() != 1) {
      continue;
    }
    switch (MatchHostCompound(complex.compounds.front(), context)) {
      case HostMatch::kMatches:
        return HostMatch::kMatches;
      case HostMatch::kFails:
        match = HostMatch::kFails;
        break;
      case HostMatch::kUnknown:
        break;
    }
  }
  return match;
}

SelectorChecker::HostMatch SelectorChecker::MatchHostSimple(
    const CssSimpleSelector& simple,
    const Context& context) const {
  // Blink's MatchShadowHost().
  if (simple.match != Match::kPseudoClass) {
    return HostMatch::kUnknown;
  }
  switch (simple.pseudo_type) {
    case Pseudo::kIs:
    case Pseudo::kWhere:
    case Pseudo::kAny:
      return MatchHostInList(*simple.selector_list, context);
    case Pseudo::kNot:
      switch (MatchHostInList(*simple.selector_list, context)) {
        case HostMatch::kMatches:
          return HostMatch::kFails;
        case HostMatch::kFails:
          return HostMatch::kMatches;
        case HostMatch::kUnknown:
          return HostMatch::kUnknown;
      }
      NOTREACHED();
    case Pseudo::kParent:
      if (simple.selector_list) {
        return MatchHostInList(*simple.selector_list, context);
      }
      [[fallthrough]];
    case Pseudo::kHost:
    case Pseudo::kHostContext:
    case Pseudo::kScope:
    case Pseudo::kHas:
    // The anchor of a :has() argument, which the host is for :host:has().
    case Pseudo::kRelativeAnchor:
      return CheckOne(simple, context) ? HostMatch::kMatches
                                       : HostMatch::kFails;
    default:
      return HostMatch::kUnknown;
  }
}

bool SelectorChecker::CheckOne(const CssSimpleSelector& selector,
                               const Context& context) const {
  const Element& element = *context.element;
  switch (selector.match) {
    case Match::kTag:
      return MatchesTag(selector, element);
    case Match::kId: {
      const std::u16string* id = element.FindAttribute(u"id");
      if (!id) {
        return false;
      }
      return element.GetDocument().InQuirksMode()
                 ? base::ToLowerASCII(*id) == selector.name
                 : *id == selector.name;
    }
    case Match::kClass: {
      const std::u16string* classes = element.FindAttribute(u"class");
      return classes && ClassListContains(*classes, selector.name,
                                          element.GetDocument().InQuirksMode());
    }
    case Match::kAttributeSet:
    case Match::kAttributeExact:
    case Match::kAttributeList:
    case Match::kAttributeHyphen:
    case Match::kAttributeBegin:
    case Match::kAttributeEnd:
    case Match::kAttributeContain:
      return AnyAttributeMatches(selector, element);
    case Match::kPseudoClass:
      return CheckPseudoClass(selector, context);
    case Match::kPseudoElement:
      // Blink's SelectorQuery leaves out a selector with a pseudo-element,
      // and no element of the tree is one.
      return mode_ == Mode::kStyle && !context.is_nested &&
             CheckPseudoElement(selector, context);
  }
  NOTREACHED();
}

bool SelectorChecker::MatchesAnyInList(const CssSelectorList& list,
                                       const Context& context) const {
  for (const CssComplexSelector& complex : list.complexes) {
    if (complex.compounds.empty()) {
      continue;
    }
    if (MatchSelector({.complex = &complex,
                       .index = complex.compounds.size() - 1,
                       .end = complex.compounds.back().simples.size(),
                       .element = context.element,
                       .relative_anchor = context.relative_anchor,
                       .is_nested = true,
                       .pseudo_id = context.pseudo_id}) ==
        MatchStatus::kMatches) {
      return true;
    }
  }
  return false;
}

bool SelectorChecker::CheckPseudoElement(const CssSimpleSelector& selector,
                                         const Context& context) const {
  switch (selector.pseudo_type) {
    case Pseudo::kPart:
      return part_names_ &&
             std::ranges::all_of(selector.arguments,
                                 [this](const std::u16string& name) {
                                   return part_names_->Contains(name);
                                 });
    case Pseudo::kSlotted:
      // Its argument is about the element in no tree's context.
      return SelectorChecker(mode_, nullptr, nullptr, nullptr)
          .MatchesList(*selector.selector_list, *context.element);
    default: {
      // ::cue is for the text of a video's tracks, which a Page does not show.
      const std::u16string_view shadow_pseudo_id =
          ShadowPseudoIdOfSelector(selector);
      return context.target && !shadow_pseudo_id.empty() &&
             context.target->shadow_pseudo_id == shadow_pseudo_id;
    }
  }
}

bool SelectorChecker::CheckPseudoHost(const CssSimpleSelector& selector,
                                      const Element& element) const {
  // It matches the host of the shadow tree whose context this is, if the host
  // matches the argument in its own tree scope's context: that of the shadow
  // root that holds it, or of its document, even while it is detached.
  if (!shadow_host_ || &element != shadow_host_) {
    return false;
  }
  if (!selector.selector_list) {
    return true;
  }
  const ShadowRoot* const containing_root = element.ContainingShadowRoot();
  const Node* const scope =
      containing_root ? static_cast<const Node*>(containing_root)
                      : static_cast<const Node*>(&element.GetDocument());
  return SelectorChecker(mode_, scope, scope, nullptr)
      .MatchesList(*selector.selector_list, element);
}

bool SelectorChecker::CheckPseudoHostContext(const CssSimpleSelector& selector,
                                             const Element& element) const {
  // The host, if it or one of its ancestors in the flat tree matches the
  // argument outside any shadow tree's context.
  if (!shadow_host_ || &element != shadow_host_ || !selector.selector_list) {
    return false;
  }
  const SelectorChecker checker(mode_, nullptr, nullptr, nullptr);
  for (const Element* ancestor = &element; ancestor;
       ancestor = ancestor->FlatTreeParentElement()) {
    if (checker.MatchesList(*selector.selector_list, *ancestor)) {
      return true;
    }
  }
  return false;
}

bool SelectorChecker::CheckPseudoScope(const Element& element) const {
  if (!scope_) {
    return false;
  }
  if (scope_->IsElementNode()) {
    return scope_ == &element;
  }
  return &element == element.GetDocument().DocumentElement();
}

bool SelectorChecker::AreLaterSiblingsKnown(const Element& element) const {
  const Element* const parent = element.ParentElement();
  return mode_ == Mode::kQuery || !parent ||
         parent->IsFinishedParsingChildren();
}

// Blink's CheckPseudoHas(): whether an element that a relative selector of
// the list matches lies where its first relation says from `anchor`: below
// it for a descendant or child relation, and among its later siblings, or
// below them, for a sibling relation.
bool SelectorChecker::CheckPseudoHas(const CssSimpleSelector& selector,
                                     const Element& anchor) const {
  for (const CssComplexSelector& complex : selector.selector_list->complexes) {
    if (complex.compounds.size() < 2) {
      continue;
    }
    const CssRelation first = complex.compounds[1].relation;
    const bool below = first == CssRelation::kRelativeDescendant ||
                       first == CssRelation::kRelativeChild;
    const auto matches = [&](const Element& candidate) {
      return MatchSelector({.complex = &complex,
                            .index = complex.compounds.size() - 1,
                            .end = complex.compounds.back().simples.size(),
                            .element = &candidate,
                            .relative_anchor = &anchor,
                            .is_nested = true}) == MatchStatus::kMatches;
    };
    const auto any_in_subtree = [&](const Node& root, bool with_root) {
      if (with_root && root.IsElementNode() &&
          matches(static_cast<const Element&>(root))) {
        return true;
      }
      for (const Node* node = root.FirstChild(); node;
           node = node->NextInTree(&root)) {
        if (node->IsElementNode() &&
            matches(static_cast<const Element&>(*node))) {
          return true;
        }
      }
      return false;
    };
    // At the host in the context of its shadow tree, it looks below in the
    // shadow tree and at no sibling, as Blink's kShadowRootSubtree.
    const bool in_shadow_tree = &anchor == shadow_host_;
    if (below) {
      const Node& root = in_shadow_tree
                             ? static_cast<const Node&>(*anchor.GetShadowRoot())
                             : static_cast<const Node&>(anchor);
      if (any_in_subtree(root, /*with_root=*/false)) {
        return true;
      }
      continue;
    }
    if (in_shadow_tree) {
      continue;
    }
    // Past a sibling relation, a later relation may reach below a sibling.
    const bool reaches_below =
        std::any_of(complex.compounds.begin() + 2, complex.compounds.end(),
                    [](const CssCompoundSelector& compound) {
                      return compound.relation == CssRelation::kDescendant ||
                             compound.relation == CssRelation::kChild;
                    });
    for (const Element* sibling = anchor.NextElementSibling(); sibling;
         sibling = sibling->NextElementSibling()) {
      if (reaches_below ? any_in_subtree(*sibling, /*with_root=*/true)
                        : matches(*sibling)) {
        return true;
      }
    }
  }
  return false;
}

unsigned SelectorChecker::NthIndex(const Element& element,
                                   const CssSelectorList* filter,
                                   bool of_type,
                                   bool from_end,
                                   const Context& context) const {
  if (!element.ParentNode()) {
    return 1;
  }
  unsigned index = 1;
  for (const Element* sibling = from_end ? element.NextElementSibling()
                                         : element.PreviousElementSibling();
       sibling; sibling = from_end ? sibling->NextElementSibling()
                                   : sibling->PreviousElementSibling()) {
    bool counts = true;
    if (of_type) {
      counts = HasSameTag(*sibling, element);
    } else if (filter) {
      Context sibling_context = context;
      sibling_context.element = sibling;
      counts = MatchesAnyInList(*filter, sibling_context);
    }
    if (counts) {
      ++index;
    }
  }
  return index;
}

// static
bool SelectorChecker::ShouldMatchHoverOrActive(
    const CssSimpleSelector& selector,
    const Context& context) {
  // If we're in quirks mode, then :hover and :active should never match anchors
  // with no href and *:hover and *:active should not match anything. This is
  // specified in https://quirks.spec.whatwg.org/#the-:active-and-:hover-quirk
  if (!context.element->GetDocument().InQuirksMode() || context.is_nested ||
      pseudo_class_state::IsLink(*context.element)) {
    return true;
  }
  // One that stands behind another simple selector, which has matched, may. The
  // first of its compound may only if one other than these two follows it.
  const base::span<const CssSimpleSelector> simples =
      base::span(context.complex->compounds[context.index].simples)
          .first(context.end);
  const auto self = std::ranges::find(
      simples, &selector,
      [](const CssSimpleSelector& simple) { return &simple; });
  if (self == simples.end()) {
    return false;
  }
  if (self != simples.begin()) {
    return true;
  }
  return std::any_of(
      self + 1, simples.end(), [](const CssSimpleSelector& simple) {
        return simple.match != CssSimpleSelector::Match::kPseudoClass ||
               (simple.pseudo_type != Pseudo::kHover &&
                simple.pseudo_type != Pseudo::kActive);
      });
}

bool SelectorChecker::CheckPseudoClass(const CssSimpleSelector& selector,
                                       const Context& context) const {
  const Element& element = *context.element;
  namespace state = pseudo_class_state;
  switch (selector.pseudo_type) {
    case Pseudo::kNot:
      return !MatchesAnyInList(*selector.selector_list, context);
    case Pseudo::kIs:
    case Pseudo::kWhere:
    case Pseudo::kAny:
      return MatchesAnyInList(*selector.selector_list, context);
    case Pseudo::kHas:
      return CheckPseudoHas(selector, element);
    case Pseudo::kRelativeAnchor:
      return context.relative_anchor == &element;
    case Pseudo::kParent:
      return selector.selector_list
                 ? MatchesAnyInList(*selector.selector_list, context)
                 : CheckPseudoScope(element);
    case Pseudo::kScope:
      return CheckPseudoScope(element);
    case Pseudo::kEmpty:
      return IsEmpty(element);
    case Pseudo::kFirstChild:
      return !element.PreviousElementSibling();
    case Pseudo::kLastChild:
      return AreLaterSiblingsKnown(element) && !element.NextElementSibling();
    case Pseudo::kOnlyChild:
      if (IsTransitionPseudoElement(context.pseudo_id)) {
        const ViewTransitionRun* const transition =
            DocumentViewTransitions::RunOf(element);
        return transition && context.target &&
               transition->MatchesOnlyChild(context.pseudo_id,
                                            context.target->pseudo_argument);
      }
      return AreLaterSiblingsKnown(element) &&
             !element.PreviousElementSibling() && !element.NextElementSibling();
    case Pseudo::kFirstOfType:
      return NthIndex(element, nullptr, /*of_type=*/true, /*from_end=*/false,
                      context) == 1;
    case Pseudo::kLastOfType:
      return AreLaterSiblingsKnown(element) &&
             NthIndex(element, nullptr, /*of_type=*/true, /*from_end=*/true,
                      context) == 1;
    case Pseudo::kOnlyOfType:
      return AreLaterSiblingsKnown(element) &&
             NthIndex(element, nullptr, /*of_type=*/true, /*from_end=*/false,
                      context) == 1 &&
             NthIndex(element, nullptr, /*of_type=*/true, /*from_end=*/true,
                      context) == 1;
    case Pseudo::kNthChild:
    case Pseudo::kNthLastChild: {
      const bool from_end = selector.pseudo_type == Pseudo::kNthLastChild;
      if (from_end && !AreLaterSiblingsKnown(element)) {
        return false;
      }
      const CssSelectorList* filter = selector.selector_list.get();
      // With "of", the element itself must match the list.
      if (filter && !MatchesAnyInList(*filter, context)) {
        return false;
      }
      return MatchNth(
          selector.nth_a, selector.nth_b,
          NthIndex(element, filter, /*of_type=*/false, from_end, context));
    }
    case Pseudo::kNthOfType:
    case Pseudo::kNthLastOfType: {
      const bool from_end = selector.pseudo_type == Pseudo::kNthLastOfType;
      return (!from_end || AreLaterSiblingsKnown(element)) &&
             MatchNth(selector.nth_a, selector.nth_b,
                      NthIndex(element, nullptr, /*of_type=*/true, from_end,
                               context));
    }
    case Pseudo::kRoot:
      return &element == element.GetDocument().DocumentElement();
    case Pseudo::kAnyLink:
    case Pseudo::kWebkitAnyLink:
    case Pseudo::kLink:
      return state::IsLink(element);
    case Pseudo::kVisited:
      // A Page keeps no history of visited links.
      return false;
    case Pseudo::kEnabled:
      // Of the pseudo-elements, the parser takes this only after
      // ::scroll-button(), which is enabled until layout finds nothing that
      // way.
      return context.pseudo_id != kPseudoIdNone ||
             state::MatchesEnabled(element);
    case Pseudo::kDisabled:
      return context.pseudo_id == kPseudoIdNone &&
             state::MatchesDisabled(element);
    case Pseudo::kChecked:
      return state::IsChecked(element);
    case Pseudo::kDefault:
      return state::IsDefault(element);
    case Pseudo::kIndeterminate:
      return state::IsIndeterminate(element);
    case Pseudo::kRequired:
      return state::IsRequired(element);
    case Pseudo::kOptional:
      return state::IsOptional(element);
    case Pseudo::kReadWrite:
      return state::IsReadWrite(element);
    case Pseudo::kReadOnly:
      return state::IsReadOnly(element);
    case Pseudo::kPlaceholderShown:
      return state::IsPlaceholderShown(element);
    case Pseudo::kValid:
      return state::IsValid(element);
    case Pseudo::kInvalid:
      return state::IsInvalid(element);
    case Pseudo::kUserInvalid:
      return state::IsUserInvalid(element);
    case Pseudo::kUserValid:
      return state::IsUserValid(element);
    case Pseudo::kInRange:
      return state::IsInRange(element);
    case Pseudo::kOutOfRange:
      return state::IsOutOfRange(element);
    case Pseudo::kActiveViewTransition:
      return DocumentViewTransitions::RunOf(element) != nullptr;
    case Pseudo::kActiveViewTransitionType: {
      const ViewTransitionRun* const transition =
          DocumentViewTransitions::RunOf(element);
      return transition && transition->MatchesTypes(selector.arguments);
    }
    case Pseudo::kDefined:
      return state::IsDefined(element);
    case Pseudo::kHasSlotted:
      // A slot of a shadow tree that shows something, which the parser takes
      // only with CSSPseudoHasSlotted.
      return element.HasHTMLTagName(u"slot") &&
             !static_cast<const HTMLSlotElement&>(element)
                  .FlattenedAssignedNodes()
                  .empty();
    case Pseudo::kOpen:
      return state::IsOpen(element);
    case Pseudo::kModal:
      return state::IsModal(element);
    case Pseudo::kPopoverOpen:
      return state::IsPopoverOpen(element);
    case Pseudo::kTextField:
      return state::IsTextField(element);
    case Pseudo::kLang:
      return MatchesLang(element, selector);
    case Pseudo::kDir: {
      bool goes_by_text = false;
      const bool matches = MatchesDir(element, selector, goes_by_text);
      // Only a style, not a query, goes by the text from then on.
      if (goes_by_text && mode_ == Mode::kStyle) {
        if (StyleEngine* const engine =
                element.GetDocument().GetStyleEngine()) {
          engine->DidAskForTextDirection();
        }
      }
      return matches;
    }
    case Pseudo::kState: {
      // A custom element whose ElementInternals' states hold the identifier,
      // as Blink's MatchesState(), case-sensitively.
      if (!element.IsHTMLElement()) {
        return false;
      }
      const ElementInternals* const internals =
          static_cast<const HTMLElement&>(element).GetElementInternals();
      const CustomStateSet* const states =
          internals ? internals->ExistingStates() : nullptr;
      return states && !selector.arguments.empty() &&
             states->Has(selector.arguments.front());
    }
    case Pseudo::kHost:
      return CheckPseudoHost(selector, element);
    case Pseudo::kHostContext:
      return CheckPseudoHostContext(selector, element);
    case Pseudo::kTarget:
      // The element that the fragment of its document's URL indicates.
      return &element == element.GetDocument().CssTarget() ||
             (IsSVGElement(&element) &&
              static_cast<const SVGElement&>(element).IsResourceTarget());
    // What only the user agent's style sheets ask.
    case Pseudo::kIsHtml:
      return element.GetDocument().IsHTMLDocument();
    case Pseudo::kHasDatalist:
      return element.HasHTMLTagName(u"input") &&
             static_cast<const HTMLInputElement&>(element).DataList();
    case Pseudo::kHostHasNonAutoAppearance: {
      // Every part has its style again as its control's changes
      // (StyleEngine::UpdateStyle()).
      const Element* const host = element.IsInUserAgentShadowRoot()
                                      ? element.OwnerShadowHost()
                                      : nullptr;
      const ComputedStyle* const style =
          host ? host->LastComputedStyle().get() : nullptr;
      return style && style->EffectiveAppearance() != AppearanceValue::kNone;
    }
    case Pseudo::kListBox:
      return element.HasHTMLTagName(u"select") &&
             !static_cast<const HTMLSelectElement&>(element).UsesMenuList();
    case Pseudo::kSelectHasSlottedButton:
      return element.HasHTMLTagName(u"select") &&
             static_cast<const HTMLSelectElement&>(element)
                 .MatchesHasSlottedButton();
    case Pseudo::kDialogInTopLayer:
      return state::IsDialogInTopLayer(element);
    case Pseudo::kPopoverInTopLayer:
      return state::IsPopoverInTopLayer(element);
    // A pseudo-element, which a scroll marker is in Blink, has no focus here.
    case Pseudo::kFocus:
      return context.pseudo_id == kPseudoIdNone &&
             MatchesFocusPseudoClass(element);
    case Pseudo::kFocusVisible:
      return MatchesFocusVisiblePseudoClass(element);
    case Pseudo::kFocusWithin:
      return element.HasFocusWithin();
    case Pseudo::kActive:
      return element.IsActive() && ShouldMatchHoverOrActive(selector, context);
    case Pseudo::kHover:
      return element.IsHovered() && ShouldMatchHoverOrActive(selector, context);
    case Pseudo::kMultiSelectFocus:
      return element.HasHTMLTagName(u"option") &&
             static_cast<const HTMLOptionElement&>(element)
                 .IsMultiSelectFocused();
    default:
      // What needs style, layout, media, a fullscreen element, a view
      // transition or autofill, none of which a Page has: :autofill,
      // :fullscreen, :picture-in-picture and the rest, as Chrome answers them
      // for a page without them.
      return false;
  }
}

}  // namespace mitto
