// Copyright (C) 1999-2003 Lars Knoll (knoll@kde.org)
//               1999 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2004, 2006, 2007, 2008, 2009, 2010, 2013 Apple Inc. All rights
// reserved.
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
// Copyright (C) 2008 Apple Inc. All rights reserved.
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
// A list of selectors as the selector parser makes it, with what Blink's
// CSSSelector holds of each simple selector:
// https://drafts.csswg.org/selectors/
//
// Blink keeps a list in one array, compounds stored right to left; this keeps
// a tree of lists, complex selectors and compounds, each from left to right,
// which holds the same and needs no pointer arithmetic to walk. A list does not
// change once it is parsed, and is shared: a nesting selector holds the list of
// the rule that its own is nested in, where Blink's holds the rule.
//
// Upstream: third_party/blink/renderer/core/css/css_selector.h
// Upstream: third_party/blink/renderer/core/css/css_selector.cc
// Upstream: third_party/blink/renderer/core/css/css_selector_list.h

#ifndef MITTO_CSS_CSS_SELECTOR_H_
#define MITTO_CSS_CSS_SELECTOR_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_namespaces.h"
#include "mitto/css/css_nesting_type.h"

namespace mitto {

// Blink's CSSSelector::PseudoType: what a pseudo-class or pseudo-element is.
enum class CssPseudoType : uint8_t {
  kUnknown,
  kActive,
  kActiveOption,
  kActiveViewTransition,
  kActiveViewTransitionType,
  kAfter,
  kAnimatedImage,
  kAny,
  kAnyLink,
  kAutofill,
  kAutofillPreviewed,
  kAutofillSelected,
  kBackdrop,
  kBefore,
  kBlinkInternalElement,
  kBuffering,
  kCheckMark,
  kChecked,
  kColumn,
  kCornerPresent,
  kCue,
  kCurrent,
  kDecrement,
  kDefault,
  kDefined,
  kDetailsContent,
  kDialogInTopLayer,
  kDir,
  kDisabled,
  kDoubleButton,
  kDrag,
  kEmpty,
  kEnabled,
  kEnd,
  kExpandIcon,
  kFileSelectorButton,
  kFiltered,
  kFirstChild,
  kFirstLetter,
  kFirstLine,
  kFirstOfType,
  kFirstPage,
  kFocus,
  kFocusVisible,
  kFocusWithin,
  kFullPageMedia,
  kFullScreen,
  kFullScreenAncestor,
  kFullscreen,
  kFutureCue,
  kGrammarError,
  kHas,
  kHasDatalist,
  kHasOpenMenuitem,
  kHasSlotted,
  kHighlight,
  kHorizontal,
  kHost,
  kHostContext,
  kHostHasNonAutoAppearance,
  kHover,
  kInRange,
  kIncrement,
  kIndeterminate,
  kInterestButton,
  kInterestSource,
  kInterestTarget,
  kInvalid,
  kIs,
  kIsHtml,
  kLang,
  kLastChild,
  kLastOfType,
  kLeftPage,
  kLink,
  kLinkTo,
  kListBox,
  kMarker,
  kMenulistPopoverWithMenulistAnchor,
  kModal,
  kMultiSelectFocus,
  kMuted,
  kNavigationSource,
  kNoButton,
  kNot,
  kNthChild,
  kNthLastChild,
  kNthLastOfType,
  kNthOfType,
  kOnlyChild,
  kOnlyOfType,
  kOpen,
  kOptional,
  kOutOfRange,
  kOverscrollAreaParent,
  kOverscrollBackdrop,
  kOverscrollClosed,
  kOverscrollOpen,
  // The nesting selector, &, which matches what the selectors of the parent
  // rule do, and as :scope outside a nested rule.
  kParent,
  kPart,
  kPastCue,
  kPaused,
  kPermissionGranted,
  kPermissionIcon,
  kPicker,
  kPickerIcon,
  kPictureInPicture,
  kPlaceholder,
  kPlaceholderShown,
  kPlaying,
  kPopoverInTopLayer,
  kPopoverOpen,
  kReadOnly,
  kReadWrite,
  // The anchor of a relative selector in :has(), which the parser puts first.
  kRelativeAnchor,
  kRequired,
  kResizer,
  kRightPage,
  kRoot,
  kScope,
  kScrollButton,
  kScrollMarker,
  kScrollMarkerGroup,
  kScrollbar,
  kScrollbarButton,
  kScrollbarCorner,
  kScrollbarThumb,
  kScrollbarTrack,
  kScrollbarTrackPiece,
  kSearchText,
  kSeeking,
  kSelectContainsInput,
  kSelectHasSlottedButton,
  kSelectListbox,
  kSelection,
  kSingleButton,
  kSkeleton,
  kSlotted,
  kSpatialNavigationFocus,
  kSpellingError,
  kStalled,
  kStart,
  kState,
  kTarget,
  kTargetAfter,
  kTargetBefore,
  kTargetCurrent,
  kTargetText,
  kTextField,
  kToolFormActive,
  kToolSubmitActive,
  kUnbounded,
  // An argument of a forgiving list that does not parse, which is kept for
  // the nesting selector or the :scope in it, and matches nothing.
  kUnparsed,
  kUserInvalid,
  kUserValid,
  kValid,
  kVertical,
  kVideoPersistent,
  kVideoPersistentAncestor,
  kViewTransition,
  kViewTransitionGroup,
  kViewTransitionGroupChildren,
  kViewTransitionImagePair,
  kViewTransitionNew,
  kViewTransitionOld,
  kVisited,
  kVolumeLocked,
  kWebKitAutofill,
  kWebKitCustomElement,
  kWebkitAnyLink,
  kWhere,
  kWindowInactive,
  kXrOverlay,
};

struct CssSelectorList;

// How much a selector counts in the cascade, as CSSSelector::Specificity() has
// it: a byte each for IDs, for classes with what counts as them, and for types
// with pseudo-elements, each at its most if there are more.
// https://drafts.csswg.org/selectors/#specificity-rules
inline constexpr uint32_t kCssIdSpecificity = 0x010000;
inline constexpr uint32_t kCssClassLikeSpecificity = 0x000100;
inline constexpr uint32_t kCssTagSpecificity = 0x000001;

// The combinator that a pseudo-element has before it without being written with
// one, as Blink's parser puts it there: the element that the selectors before
// it match is the host of the user agent's shadow tree that holds it, the slot
// that it is assigned to, or the host that shows it as a part.
enum class CssImplicitCombinator : uint8_t {
  kNone,
  kUaShadow,
  kShadowSlot,
  kShadowPart,
};

// One simple selector.
struct CssSimpleSelector {
  // Blink's CSSSelector::MatchType, but for kUniversalTag, which is a kTag
  // without a name.
  enum class Match : uint8_t {
    kTag,
    kId,
    kClass,
    kAttributeSet,
    kAttributeExact,
    kAttributeList,
    kAttributeHyphen,
    kAttributeBegin,
    kAttributeEnd,
    kAttributeContain,
    kPseudoClass,
    kPseudoElement,
  };
  // The namespace that a type or attribute selector matches: any, which a
  // type selector without a prefix has with no default namespace; none, which
  // an attribute selector without a prefix has; or that of `namespace_uri`.
  enum class Namespace : uint8_t {
    kAny,
    kNone,
    kUri,
  };
  // How an attribute selector compares values: as the attribute says, in any
  // case for the flag i, or in case for the flag s.
  enum class AttributeCase : uint8_t {
    kDefault,
    kInsensitive,
    kSensitive,
  };

  explicit CssSimpleSelector(Match match);
  // & of a rule nested in one with the selectors `parent`, or of no nested
  // rule, for null.
  static CssSimpleSelector Nesting(scoped_refptr<const CssSelectorList> parent,
                                   bool is_implicit);
  // `text`, an argument of a forgiving list that does not parse, with a
  // selector of `nesting_type` in it.
  static CssSimpleSelector Unparsed(CssNestingType nesting_type,
                                    std::u16string text);

  CssSimpleSelector(const CssSimpleSelector&);
  CssSimpleSelector& operator=(const CssSimpleSelector&);
  CssSimpleSelector(CssSimpleSelector&&);
  CssSimpleSelector& operator=(CssSimpleSelector&&);
  ~CssSimpleSelector();

  bool IsAttributeSelector() const {
    return match >= Match::kAttributeSet && match <= Match::kAttributeContain;
  }
  bool IsHostPseudoClass() const {
    return pseudo_type == CssPseudoType::kHost ||
           pseudo_type == CssPseudoType::kHostContext;
  }
  // Whether it is a placeholder that only says what it was.
  bool IsUnparsedInvalid() const {
    return pseudo_type == CssPseudoType::kUnparsed &&
           unparsed_nesting_type == CssNestingType::kNone;
  }
  // kNesting for &, kScope for :scope, what a placeholder holds, and else
  // kNone. The selectors in its parentheses do not count.
  CssNestingType NestingType() const;
  // IsOrContainsHostPseudoClass(): whether it is a host pseudo-class, or one of
  // the selectors in its parentheses, or of the parent rule for &, has one in
  // its last compound.
  bool ContainsHostPseudoClass() const;
  // IsDeeplyHostPseudoClass(): whether it is a host pseudo-class, or stands for
  // a single selector that begins its last compound with one.
  bool IsDeeplyHostPseudoClass() const;
  // GetImplicitCombinatorForMatching().
  CssImplicitCombinator ImplicitCombinator() const;
  uint32_t Specificity() const;

  Match match;
  CssPseudoType pseudo_type = CssPseudoType::kUnknown;
  // A type selector's local name, empty for the universal selector, as "\*" is
  // a name too; an ID's or a class's name, in lower case in a document in
  // quirks mode; an attribute selector's local name; a pseudo-class's or
  // pseudo-element's name in lower case.
  std::u16string name;
  // An attribute selector's value; what a placeholder stands for; or an ID or
  // a class as it was written, if that is not its name.
  std::u16string value;
  Namespace name_space = Namespace::kAny;
  // For kUri.
  CssNamespaceUri namespace_uri;
  // The prefix that a type or attribute selector is written with, "*" for any
  // namespace, or nullopt for none, which a type selector in the default
  // namespace also has.
  std::optional<std::u16string> namespace_prefix;
  // Whether the parser put it there: "*" of a default namespace, and & or
  // :scope before a nested selector that has none.
  bool is_implicit = false;
  // What a placeholder holds.
  CssNestingType unparsed_nesting_type = CssNestingType::kNone;
  AttributeCase attribute_case = AttributeCase::kDefault;
  // The idents in the parentheses of :dir(), :state(), :lang(), ::part(),
  // ::picker(), ::highlight(), ::scroll-button(),
  // :active-view-transition-type() and the view transition pseudo-elements. An
  // empty one is the "*" of ::highlight() or a view transition.
  std::vector<std::u16string> arguments;
  // An+B of the :nth-*() pseudo-classes.
  int nth_a = 0;
  int nth_b = 0;
  // The selectors in the parentheses of :is(), :where(), :not(), :has(),
  // :-webkit-any(), :host(), :host-context(), ::cue(), ::slotted(), and of
  // :nth-child() and :nth-last-child() after "of". For &, the selectors of the
  // parent rule, or null outside a nested rule.
  scoped_refptr<const CssSelectorList> selector_list;
};

// The relation of a compound to the one before it, as Blink's
// CSSSelector::RelationType has it for the relations a parser makes outside
// nested rules.
enum class CssRelation : uint8_t {
  // The first compound of a complex selector.
  kNone,
  kDescendant,
  kChild,
  kDirectAdjacent,
  kIndirectAdjacent,
  // The relation of a relative selector's first compound to the anchor of
  // :has().
  kRelativeDescendant,
  kRelativeChild,
  kRelativeDirectAdjacent,
  kRelativeIndirectAdjacent,
};

struct CssCompoundSelector {
  CssCompoundSelector();
  CssCompoundSelector(const CssCompoundSelector&);
  CssCompoundSelector& operator=(const CssCompoundSelector&);
  CssCompoundSelector(CssCompoundSelector&&);
  CssCompoundSelector& operator=(CssCompoundSelector&&);
  ~CssCompoundSelector();

  bool HasPseudoElement() const;
  // Where the simple selectors that match one element begin, of those before
  // `end`: at the last pseudo-element with a combinator of its own, if there is
  // one, and else at the first.
  size_t StartOfElement(size_t end) const;

  CssRelation relation = CssRelation::kNone;
  // From left to right. Never empty: a type selector that matches any
  // element in any namespace is left out.
  std::vector<CssSimpleSelector> simples;
};

struct CssComplexSelector {
  CssComplexSelector();
  // Of one compound with one selector.
  explicit CssComplexSelector(CssSimpleSelector simple);
  CssComplexSelector(const CssComplexSelector&);
  CssComplexSelector& operator=(const CssComplexSelector&);
  CssComplexSelector(CssComplexSelector&&);
  CssComplexSelector& operator=(CssComplexSelector&&);
  ~CssComplexSelector();

  // Whether one of its compounds holds a pseudo-element, which Blink's
  // SelectorQuery leaves out: no element matches it.
  bool HasPseudoElement() const;
  // As CssSelectorList::NestingType().
  CssNestingType NestingType() const;
  uint32_t Specificity() const;
  // The simple selectors that match the element at its end, which a rule with
  // this selector is for. Never empty.
  base::span<const CssSimpleSelector> Subject() const;

  // Blink's SelectorText(), as CSSOM serializes a selector:
  // https://drafts.csswg.org/cssom/#serialize-a-selector
  std::u16string SelectorText() const;

  // From left to right.
  std::vector<CssCompoundSelector> compounds;
};

struct CssSelectorList : public base::RefCounted<CssSelectorList> {
  CssSelectorList();
  explicit CssSelectorList(std::vector<CssComplexSelector> complexes);
  CssSelectorList(const CssSelectorList&) = delete;
  CssSelectorList& operator=(const CssSelectorList&) = delete;

  // Blink's SelectorsText(), which selectorText gives.
  std::u16string SelectorsText() const;
  // The strongest of what its selectors hold, also in parentheses: & counts as
  // :scope, but not the other way round.
  CssNestingType NestingType() const;
  // That of the most specific of its selectors.
  uint32_t MaximumSpecificity() const;

  // Empty only for a forgiving list, such as that of :is(), where none of
  // its selectors parsed.
  std::vector<CssComplexSelector> complexes;

 private:
  friend class base::RefCounted<CssSelectorList>;
  ~CssSelectorList();
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_SELECTOR_H_
