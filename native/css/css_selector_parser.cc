// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/css/css_selector_parser.h"

#include <stddef.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/compiler_specific.h"
#include "base/memory/raw_ref.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

namespace {

using Match = CssSimpleSelector::Match;
using Namespace = CssSimpleSelector::Namespace;
using Pseudo = CssPseudoType;

bool EqualsIgnoringASCIICase(std::u16string_view a, std::string_view b) {
  return base::EqualsCaseInsensitiveASCII(a, base::ASCIIToUTF16(b));
}

bool IsDelimiter(const CssToken& token, char32_t delimiter) {
  return token.type == CssTokenType::kDelimiter && token.delimiter == delimiter;
}

// Blink's ClampTo<int>() of a token's value.
int ClampToInt(double value) {
  if (std::isnan(value)) {
    return 0;
  }
  if (value >= static_cast<double>(std::numeric_limits<int>::max())) {
    return std::numeric_limits<int>::max();
  }
  if (value <= static_cast<double>(std::numeric_limits<int>::min())) {
    return std::numeric_limits<int>::min();
  }
  return static_cast<int>(value);
}

bool IsUnicodeWhitespace(char16_t c) {
  // WTF's IsUnicodeWhitespace(): ASCII whitespace and the characters of
  // Unicode's Zs, Zl and Zp categories that it lists.
  return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' ||
         c == '\r' || c == 0x85 || c == 0xA0 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 ||
         c == 0x202F || c == 0x205F || c == 0x3000;
}

// Blink's StripWhiteSpace(), which leaves what a name can hold but for the
// spaces that Unicode has as white space neutral.
std::u16string_view StripWhitespace(std::u16string_view text) {
  const auto is_space = [](char16_t c) {
    return c == ' ' || (c >= '\t' && c <= '\r') || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x205F ||
           c == 0x3000;
  };
  while (!text.empty() && is_space(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && is_space(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

// WTF's StringToIntStrict() for what follows the "n" of An+B, which starts
// with "-": digits, then any whitespace.
std::optional<int> StringToIntStrict(std::u16string_view text) {
  size_t index = 0;
  bool negative = false;
  if (index < text.size() && text[index] == '-') {
    negative = true;
    ++index;
  } else if (index < text.size() && text[index] == '+') {
    ++index;
  }
  if (index == text.size() || !base::IsAsciiDigit(text[index])) {
    return std::nullopt;
  }
  int64_t value = 0;
  while (index < text.size() && base::IsAsciiDigit(text[index])) {
    value = value * 10 + (text[index] - '0');
    if (value > static_cast<int64_t>(std::numeric_limits<int>::max()) + 1) {
      return std::nullopt;
    }
    ++index;
  }
  while (index < text.size() && IsUnicodeWhitespace(text[index])) {
    ++index;
  }
  if (index != text.size()) {
    return std::nullopt;
  }
  if (negative) {
    value = -value;
  }
  if (value > std::numeric_limits<int>::max() ||
      value < std::numeric_limits<int>::min()) {
    return std::nullopt;
  }
  return static_cast<int>(value);
}

struct PseudoName {
  std::string_view name;
  Pseudo type;
};

// Blink's kPseudoTypeWithoutArgumentsMap, sorted.
constexpr PseudoName kPseudoWithoutArguments[] = {
    {"-internal-autofill-previewed", Pseudo::kAutofillPreviewed},
    {"-internal-autofill-selected", Pseudo::kAutofillSelected},
    {"-internal-dialog-in-top-layer", Pseudo::kDialogInTopLayer},
    {"-internal-has-datalist", Pseudo::kHasDatalist},
    {"-internal-has-open-menuitem", Pseudo::kHasOpenMenuitem},
    {"-internal-is-html", Pseudo::kIsHtml},
    {"-internal-list-box", Pseudo::kListBox},
    {"-internal-media-controls-overlay-cast-button",
     Pseudo::kWebKitCustomElement},
    {"-internal-menulist-popover-with-menulist-anchor",
     Pseudo::kMenulistPopoverWithMenulistAnchor},
    {"-internal-multi-select-focus", Pseudo::kMultiSelectFocus},
    {"-internal-popover-in-top-layer", Pseudo::kPopoverInTopLayer},
    {"-internal-relative-anchor", Pseudo::kRelativeAnchor},
    {"-internal-select-contains-input", Pseudo::kSelectContainsInput},
    {"-internal-select-has-slotted-button", Pseudo::kSelectHasSlottedButton},
    {"-internal-shadow-host-has-non-auto-appearance",
     Pseudo::kHostHasNonAutoAppearance},
    {"-internal-spatial-navigation-focus", Pseudo::kSpatialNavigationFocus},
    {"-internal-text-field", Pseudo::kTextField},
    {"-internal-video-persistent", Pseudo::kVideoPersistent},
    {"-internal-video-persistent-ancestor", Pseudo::kVideoPersistentAncestor},
    {"-webkit-any-link", Pseudo::kWebkitAnyLink},
    {"-webkit-autofill", Pseudo::kWebKitAutofill},
    {"-webkit-drag", Pseudo::kDrag},
    {"-webkit-full-page-media", Pseudo::kFullPageMedia},
    {"-webkit-full-screen", Pseudo::kFullScreen},
    {"-webkit-full-screen-ancestor", Pseudo::kFullScreenAncestor},
    {"-webkit-resizer", Pseudo::kResizer},
    {"-webkit-scrollbar", Pseudo::kScrollbar},
    {"-webkit-scrollbar-button", Pseudo::kScrollbarButton},
    {"-webkit-scrollbar-corner", Pseudo::kScrollbarCorner},
    {"-webkit-scrollbar-thumb", Pseudo::kScrollbarThumb},
    {"-webkit-scrollbar-track", Pseudo::kScrollbarTrack},
    {"-webkit-scrollbar-track-piece", Pseudo::kScrollbarTrackPiece},
    {"active", Pseudo::kActive},
    {"active-option", Pseudo::kActiveOption},
    {"active-view-transition", Pseudo::kActiveViewTransition},
    {"after", Pseudo::kAfter},
    {"animated-image", Pseudo::kAnimatedImage},
    {"any-link", Pseudo::kAnyLink},
    {"autofill", Pseudo::kAutofill},
    {"backdrop", Pseudo::kBackdrop},
    {"before", Pseudo::kBefore},
    {"buffering", Pseudo::kBuffering},
    {"checked", Pseudo::kChecked},
    {"checkmark", Pseudo::kCheckMark},
    {"column", Pseudo::kColumn},
    {"corner-present", Pseudo::kCornerPresent},
    {"cue", Pseudo::kWebKitCustomElement},
    {"current", Pseudo::kCurrent},
    {"decrement", Pseudo::kDecrement},
    {"default", Pseudo::kDefault},
    {"defined", Pseudo::kDefined},
    {"details-content", Pseudo::kDetailsContent},
    {"disabled", Pseudo::kDisabled},
    {"double-button", Pseudo::kDoubleButton},
    {"empty", Pseudo::kEmpty},
    {"enabled", Pseudo::kEnabled},
    {"end", Pseudo::kEnd},
    {"expand-icon", Pseudo::kExpandIcon},
    {"file-selector-button", Pseudo::kFileSelectorButton},
    {"filtered", Pseudo::kFiltered},
    {"first", Pseudo::kFirstPage},
    {"first-child", Pseudo::kFirstChild},
    {"first-letter", Pseudo::kFirstLetter},
    {"first-line", Pseudo::kFirstLine},
    {"first-of-type", Pseudo::kFirstOfType},
    {"focus", Pseudo::kFocus},
    {"focus-visible", Pseudo::kFocusVisible},
    {"focus-within", Pseudo::kFocusWithin},
    {"fullscreen", Pseudo::kFullscreen},
    {"future", Pseudo::kFutureCue},
    {"grammar-error", Pseudo::kGrammarError},
    {"granted", Pseudo::kPermissionGranted},
    {"has-slotted", Pseudo::kHasSlotted},
    {"horizontal", Pseudo::kHorizontal},
    {"host", Pseudo::kHost},
    {"hover", Pseudo::kHover},
    {"in-range", Pseudo::kInRange},
    {"increment", Pseudo::kIncrement},
    {"indeterminate", Pseudo::kIndeterminate},
    {"interest-button", Pseudo::kInterestButton},
    {"interest-source", Pseudo::kInterestSource},
    {"interest-target", Pseudo::kInterestTarget},
    {"invalid", Pseudo::kInvalid},
    {"last-child", Pseudo::kLastChild},
    {"last-of-type", Pseudo::kLastOfType},
    {"left", Pseudo::kLeftPage},
    {"link", Pseudo::kLink},
    {"marker", Pseudo::kMarker},
    {"modal", Pseudo::kModal},
    {"muted", Pseudo::kMuted},
    {"navigation-source", Pseudo::kNavigationSource},
    {"no-button", Pseudo::kNoButton},
    {"only-child", Pseudo::kOnlyChild},
    {"only-of-type", Pseudo::kOnlyOfType},
    {"open", Pseudo::kOpen},
    {"optional", Pseudo::kOptional},
    {"out-of-range", Pseudo::kOutOfRange},
    {"overscroll-backdrop", Pseudo::kOverscrollBackdrop},
    {"overscroll-closed", Pseudo::kOverscrollClosed},
    {"overscroll-open", Pseudo::kOverscrollOpen},
    {"past", Pseudo::kPastCue},
    {"paused", Pseudo::kPaused},
    {"permission-icon", Pseudo::kPermissionIcon},
    {"picker-icon", Pseudo::kPickerIcon},
    {"picture-in-picture", Pseudo::kPictureInPicture},
    {"placeholder", Pseudo::kPlaceholder},
    {"placeholder-shown", Pseudo::kPlaceholderShown},
    {"playing", Pseudo::kPlaying},
    {"popover-open", Pseudo::kPopoverOpen},
    {"read-only", Pseudo::kReadOnly},
    {"read-write", Pseudo::kReadWrite},
    {"required", Pseudo::kRequired},
    {"right", Pseudo::kRightPage},
    {"root", Pseudo::kRoot},
    {"scope", Pseudo::kScope},
    {"scroll-marker", Pseudo::kScrollMarker},
    {"scroll-marker-group", Pseudo::kScrollMarkerGroup},
    {"search-text", Pseudo::kSearchText},
    {"seeking", Pseudo::kSeeking},
    {"select-listbox", Pseudo::kSelectListbox},
    {"selection", Pseudo::kSelection},
    {"single-button", Pseudo::kSingleButton},
    {"skeleton", Pseudo::kSkeleton},
    {"spelling-error", Pseudo::kSpellingError},
    {"stalled", Pseudo::kStalled},
    {"start", Pseudo::kStart},
    {"target", Pseudo::kTarget},
    {"target-after", Pseudo::kTargetAfter},
    {"target-before", Pseudo::kTargetBefore},
    {"target-current", Pseudo::kTargetCurrent},
    {"target-text", Pseudo::kTargetText},
    {"tool-form-active", Pseudo::kToolFormActive},
    {"tool-submit-active", Pseudo::kToolSubmitActive},
    {"unbounded", Pseudo::kUnbounded},
    {"user-invalid", Pseudo::kUserInvalid},
    {"user-valid", Pseudo::kUserValid},
    {"valid", Pseudo::kValid},
    {"vertical", Pseudo::kVertical},
    {"view-transition", Pseudo::kViewTransition},
    {"visited", Pseudo::kVisited},
    {"volume-locked", Pseudo::kVolumeLocked},
    {"window-inactive", Pseudo::kWindowInactive},
    {"xr-overlay", Pseudo::kXrOverlay},
};

// Blink's kPseudoTypeWithArgumentsMap, sorted.
constexpr PseudoName kPseudoWithArguments[] = {
    {"-internal-overscroll-area-parent", Pseudo::kOverscrollAreaParent},
    {"-webkit-any", Pseudo::kAny},
    {"active-view-transition-type", Pseudo::kActiveViewTransitionType},
    {"cue", Pseudo::kCue},
    {"dir", Pseudo::kDir},
    {"has", Pseudo::kHas},
    {"highlight", Pseudo::kHighlight},
    {"host", Pseudo::kHost},
    {"host-context", Pseudo::kHostContext},
    {"is", Pseudo::kIs},
    {"lang", Pseudo::kLang},
    {"link-to", Pseudo::kLinkTo},
    {"not", Pseudo::kNot},
    {"nth-child", Pseudo::kNthChild},
    {"nth-last-child", Pseudo::kNthLastChild},
    {"nth-last-of-type", Pseudo::kNthLastOfType},
    {"nth-of-type", Pseudo::kNthOfType},
    {"part", Pseudo::kPart},
    {"picker", Pseudo::kPicker},
    {"scroll-button", Pseudo::kScrollButton},
    {"slotted", Pseudo::kSlotted},
    {"state", Pseudo::kState},
    {"view-transition-group", Pseudo::kViewTransitionGroup},
    {"view-transition-group-children", Pseudo::kViewTransitionGroupChildren},
    {"view-transition-image-pair", Pseudo::kViewTransitionImagePair},
    {"view-transition-new", Pseudo::kViewTransitionNew},
    {"view-transition-old", Pseudo::kViewTransitionOld},
    {"where", Pseudo::kWhere},
};

// Blink's CSSSelector::NameToPseudoType(), with the runtime-enabled features
// it checks. `name` is in lower case.
Pseudo NameToPseudoType(std::u16string_view name,
                        bool has_arguments,
                        const CssSelectorFeatures& features) {
  std::string latin1;
  latin1.reserve(name.size());
  for (const char16_t c : name) {
    if (c > 0xFF) {
      return Pseudo::kUnknown;
    }
    latin1.push_back(static_cast<char>(c));
  }
  const auto find = [&latin1](const auto& table) {
    const auto* match =
        std::lower_bound(std::begin(table), std::end(table), latin1,
                         [](const PseudoName& entry, const std::string& key) {
                           return entry.name < key;
                         });
    return match != std::end(table) && match->name == latin1 ? match->type
                                                             : Pseudo::kUnknown;
  };
  const Pseudo type = has_arguments ? find(kPseudoWithArguments)
                                    : find(kPseudoWithoutArguments);
  switch (type) {
    case Pseudo::kPlaying:
    case Pseudo::kPaused:
    case Pseudo::kSeeking:
    case Pseudo::kBuffering:
    case Pseudo::kStalled:
    case Pseudo::kMuted:
    case Pseudo::kVolumeLocked:
      return features.media_element_pseudos ? type : Pseudo::kUnknown;
    case Pseudo::kPermissionGranted:
      return features.permission_elements ? type : Pseudo::kUnknown;
    case Pseudo::kTargetCurrent:
    case Pseudo::kScrollMarker:
    case Pseudo::kScrollMarkerGroup:
      return features.pseudo_scroll_markers ? type : Pseudo::kUnknown;
    case Pseudo::kTargetBefore:
    case Pseudo::kTargetAfter:
      return features.scroll_marker_target_before_after ? type
                                                        : Pseudo::kUnknown;
    case Pseudo::kScrollButton:
      return features.pseudo_scroll_buttons ? type : Pseudo::kUnknown;
    case Pseudo::kColumn:
      return features.pseudo_column ? type : Pseudo::kUnknown;
    case Pseudo::kSearchText:
    case Pseudo::kCurrent:
      return features.search_text_highlight ? type : Pseudo::kUnknown;
    case Pseudo::kToolFormActive:
    case Pseudo::kToolSubmitActive:
      return features.declarative_web_mcp ? type : Pseudo::kUnknown;
    case Pseudo::kUnbounded:
      return features.unbounded_element ? type : Pseudo::kUnknown;
    case Pseudo::kHasSlotted:
      return features.pseudo_has_slotted ? type : Pseudo::kUnknown;
    case Pseudo::kOverscrollAreaParent:
    case Pseudo::kOverscrollBackdrop:
    case Pseudo::kOverscrollClosed:
    case Pseudo::kOverscrollOpen:
      return features.overscroll_areas ? type : Pseudo::kUnknown;
    case Pseudo::kActiveOption:
    case Pseudo::kFiltered:
      return features.customizable_combobox || features.filterable_select
                 ? type
                 : Pseudo::kUnknown;
    case Pseudo::kAnimatedImage:
      return features.image_animation ? type : Pseudo::kUnknown;
    case Pseudo::kExpandIcon:
      return features.menu_elements ? type : Pseudo::kUnknown;
    case Pseudo::kNavigationSource:
      return features.navigation_source ? type : Pseudo::kUnknown;
    case Pseudo::kSkeleton:
      return features.declarative_skeletons ? type : Pseudo::kUnknown;
    default:
      return type;
  }
}

// Blink's CSSSelectorParser::ParsePseudoType().
Pseudo ParsePseudoType(std::u16string_view name,
                       bool has_arguments,
                       const CssSelectorFeatures& features) {
  const Pseudo type = NameToPseudoType(name, has_arguments, features);
  if (type != Pseudo::kUnknown) {
    return type;
  }
  if (name.starts_with(u"-webkit-")) {
    return Pseudo::kWebKitCustomElement;
  }
  if (name.starts_with(u"-internal-")) {
    return Pseudo::kBlinkInternalElement;
  }
  return Pseudo::kUnknown;
}

// Blink's CSSSelector::UpdatePseudoType(): the type of `name`, and kUnknown
// where the kind of selector does not fit it or only the user agent's style
// sheets may use it and this is none. A single colon before one of the four
// legacy pseudo-elements makes a pseudo-element.
void UpdatePseudoType(CssSimpleSelector& selector,
                      std::u16string_view name,
                      bool has_arguments,
                      bool ua_sheet,
                      const CssSelectorFeatures& features) {
  selector.name = base::ToLowerASCII(name);
  selector.pseudo_type =
      ParsePseudoType(selector.name, has_arguments, features);
  const bool is_element = selector.match == Match::kPseudoElement;
  switch (selector.pseudo_type) {
    case Pseudo::kAfter:
    case Pseudo::kBefore:
    case Pseudo::kFirstLetter:
    case Pseudo::kFirstLine:
      selector.match = Match::kPseudoElement;
      return;
    case Pseudo::kExpandIcon:
    case Pseudo::kPickerIcon:
    case Pseudo::kInterestButton:
    case Pseudo::kCheckMark:
    case Pseudo::kBackdrop:
    case Pseudo::kOverscrollBackdrop:
    case Pseudo::kCue:
    case Pseudo::kMarker:
    case Pseudo::kPart:
    case Pseudo::kPlaceholder:
    case Pseudo::kFileSelectorButton:
    case Pseudo::kResizer:
    case Pseudo::kScrollbar:
    case Pseudo::kScrollbarCorner:
    case Pseudo::kScrollbarButton:
    case Pseudo::kScrollbarThumb:
    case Pseudo::kScrollbarTrack:
    case Pseudo::kScrollbarTrackPiece:
    case Pseudo::kScrollMarker:
    case Pseudo::kScrollMarkerGroup:
    case Pseudo::kScrollButton:
    case Pseudo::kColumn:
    case Pseudo::kPicker:
    case Pseudo::kSelectListbox:
    case Pseudo::kSelection:
    case Pseudo::kWebKitCustomElement:
    case Pseudo::kSlotted:
    case Pseudo::kSearchText:
    case Pseudo::kTargetText:
    case Pseudo::kHighlight:
    case Pseudo::kSpellingError:
    case Pseudo::kGrammarError:
    case Pseudo::kViewTransition:
    case Pseudo::kViewTransitionGroup:
    case Pseudo::kViewTransitionGroupChildren:
    case Pseudo::kViewTransitionImagePair:
    case Pseudo::kViewTransitionOld:
    case Pseudo::kViewTransitionNew:
    case Pseudo::kDetailsContent:
    case Pseudo::kPermissionIcon:
    case Pseudo::kSkeleton:
      if (!is_element) {
        selector.pseudo_type = Pseudo::kUnknown;
      }
      return;
    case Pseudo::kOverscrollAreaParent:
    case Pseudo::kBlinkInternalElement:
      if (!is_element || !ua_sheet) {
        selector.pseudo_type = Pseudo::kUnknown;
      }
      return;
    case Pseudo::kHasDatalist:
    case Pseudo::kHasOpenMenuitem:
    case Pseudo::kHostHasNonAutoAppearance:
    case Pseudo::kIsHtml:
    case Pseudo::kListBox:
    case Pseudo::kMultiSelectFocus:
    case Pseudo::kSelectContainsInput:
    case Pseudo::kSpatialNavigationFocus:
    case Pseudo::kVideoPersistent:
    case Pseudo::kVideoPersistentAncestor:
      if (is_element || !ua_sheet) {
        selector.pseudo_type = Pseudo::kUnknown;
      }
      return;
    // Only @page uses these.
    case Pseudo::kFirstPage:
    case Pseudo::kLeftPage:
    case Pseudo::kRightPage:
      selector.pseudo_type = Pseudo::kUnknown;
      return;
    default:
      // The pseudo-classes.
      if (is_element) {
        selector.pseudo_type = Pseudo::kUnknown;
      }
      return;
  }
}

// Blink's CSSSelector::IsTreeAbidingPseudoElement().
bool IsTreeAbidingPseudoElement(const CssSimpleSelector& selector) {
  if (selector.match != Match::kPseudoElement) {
    return false;
  }
  switch (selector.pseudo_type) {
    case Pseudo::kCheckMark:
    case Pseudo::kBefore:
    case Pseudo::kAfter:
    case Pseudo::kExpandIcon:
    case Pseudo::kPickerIcon:
    case Pseudo::kInterestButton:
    case Pseudo::kMarker:
    case Pseudo::kPlaceholder:
    case Pseudo::kFileSelectorButton:
    case Pseudo::kBackdrop:
    case Pseudo::kOverscrollBackdrop:
    case Pseudo::kViewTransition:
    case Pseudo::kViewTransitionGroup:
    case Pseudo::kViewTransitionGroupChildren:
    case Pseudo::kViewTransitionImagePair:
    case Pseudo::kViewTransitionOld:
    case Pseudo::kViewTransitionNew:
    case Pseudo::kOverscrollAreaParent:
    case Pseudo::kSkeleton:
    case Pseudo::kScrollMarkerGroup:
    case Pseudo::kScrollMarker:
    case Pseudo::kScrollButton:
    case Pseudo::kDetailsContent:
    case Pseudo::kPicker:
    case Pseudo::kPermissionIcon:
    case Pseudo::kSelectListbox:
      return true;
    default:
      return false;
  }
}

// Blink's CSSSelector::IsElementBackedPseudoElement().
bool IsElementBackedPseudoElement(Pseudo type) {
  return type == Pseudo::kDetailsContent || type == Pseudo::kPicker ||
         type == Pseudo::kPermissionIcon || type == Pseudo::kSelectListbox;
}

// Blink's CSSSelector::IsAllowedAfterPart(): every pseudo-element but
// ::part() and ::slotted(), and the pseudo-classes that are not structural.
bool IsAllowedAfterPart(const CssSimpleSelector& selector) {
  if (selector.match != Match::kPseudoElement &&
      selector.match != Match::kPseudoClass) {
    return false;
  }
  switch (selector.pseudo_type) {
    case Pseudo::kCheckMark:
    case Pseudo::kBefore:
    case Pseudo::kAfter:
    case Pseudo::kExpandIcon:
    case Pseudo::kPickerIcon:
    case Pseudo::kInterestButton:
    case Pseudo::kPlaceholder:
    case Pseudo::kFileSelectorButton:
    case Pseudo::kFirstLine:
    case Pseudo::kFirstLetter:
    case Pseudo::kPicker:
    case Pseudo::kSelectListbox:
    case Pseudo::kSelection:
    case Pseudo::kSearchText:
    case Pseudo::kTargetText:
    case Pseudo::kHighlight:
    case Pseudo::kSpellingError:
    case Pseudo::kGrammarError:
    case Pseudo::kBackdrop:
    case Pseudo::kOverscrollBackdrop:
    case Pseudo::kCue:
    case Pseudo::kMarker:
    case Pseudo::kResizer:
    case Pseudo::kScrollbar:
    case Pseudo::kScrollbarButton:
    case Pseudo::kScrollbarCorner:
    case Pseudo::kScrollbarThumb:
    case Pseudo::kScrollbarTrack:
    case Pseudo::kScrollbarTrackPiece:
    case Pseudo::kScrollMarker:
    case Pseudo::kScrollMarkerGroup:
    case Pseudo::kScrollButton:
    case Pseudo::kColumn:
    case Pseudo::kWebKitCustomElement:
    case Pseudo::kBlinkInternalElement:
    case Pseudo::kDetailsContent:
    case Pseudo::kPermissionIcon:
    case Pseudo::kViewTransition:
    case Pseudo::kViewTransitionGroup:
    case Pseudo::kViewTransitionGroupChildren:
    case Pseudo::kViewTransitionImagePair:
    case Pseudo::kViewTransitionNew:
    case Pseudo::kViewTransitionOld:
    case Pseudo::kOverscrollAreaParent:
    case Pseudo::kSkeleton:
      return true;
    case Pseudo::kSlotted:
    case Pseudo::kPart:
      return false;
    case Pseudo::kAnimatedImage:
    case Pseudo::kAutofill:
    case Pseudo::kAutofillPreviewed:
    case Pseudo::kAutofillSelected:
    case Pseudo::kWebKitAutofill:
    case Pseudo::kActive:
    case Pseudo::kActiveOption:
    case Pseudo::kActiveViewTransition:
    case Pseudo::kActiveViewTransitionType:
    case Pseudo::kAnyLink:
    case Pseudo::kBuffering:
    case Pseudo::kChecked:
    case Pseudo::kDefault:
    case Pseudo::kDialogInTopLayer:
    case Pseudo::kDisabled:
    case Pseudo::kDrag:
    case Pseudo::kEnabled:
    case Pseudo::kFiltered:
    case Pseudo::kFocus:
    case Pseudo::kFocusVisible:
    case Pseudo::kFocusWithin:
    case Pseudo::kFullPageMedia:
    case Pseudo::kHasSlotted:
    case Pseudo::kHover:
    case Pseudo::kIndeterminate:
    case Pseudo::kInterestSource:
    case Pseudo::kInterestTarget:
    case Pseudo::kInvalid:
    case Pseudo::kLang:
    case Pseudo::kLink:
    case Pseudo::kLinkTo:
    case Pseudo::kMenulistPopoverWithMenulistAnchor:
    case Pseudo::kModal:
    case Pseudo::kMuted:
    case Pseudo::kOptional:
    case Pseudo::kOverscrollClosed:
    case Pseudo::kOverscrollOpen:
    case Pseudo::kPermissionGranted:
    case Pseudo::kPlaceholderShown:
    case Pseudo::kReadOnly:
    case Pseudo::kReadWrite:
    case Pseudo::kRequired:
    case Pseudo::kSeeking:
    case Pseudo::kSelectContainsInput:
    case Pseudo::kSelectHasSlottedButton:
    case Pseudo::kStalled:
    case Pseudo::kState:
    case Pseudo::kTarget:
    case Pseudo::kUserInvalid:
    case Pseudo::kUserValid:
    case Pseudo::kValid:
    case Pseudo::kVisited:
    case Pseudo::kVolumeLocked:
    case Pseudo::kWebkitAnyLink:
    case Pseudo::kWindowInactive:
    case Pseudo::kFullScreen:
    case Pseudo::kFullScreenAncestor:
    case Pseudo::kFullscreen:
    case Pseudo::kInRange:
    case Pseudo::kOutOfRange:
    case Pseudo::kPaused:
    case Pseudo::kPictureInPicture:
    case Pseudo::kPlaying:
    case Pseudo::kXrOverlay:
    case Pseudo::kDefined:
    case Pseudo::kDir:
    case Pseudo::kFutureCue:
    case Pseudo::kIsHtml:
    case Pseudo::kListBox:
    case Pseudo::kMultiSelectFocus:
    case Pseudo::kNavigationSource:
    case Pseudo::kOpen:
    case Pseudo::kPastCue:
    case Pseudo::kPopoverInTopLayer:
    case Pseudo::kPopoverOpen:
    case Pseudo::kRelativeAnchor:
    case Pseudo::kSpatialNavigationFocus:
    case Pseudo::kTargetCurrent:
    case Pseudo::kTargetBefore:
    case Pseudo::kTargetAfter:
    case Pseudo::kTextField:
    case Pseudo::kToolFormActive:
    case Pseudo::kToolSubmitActive:
    case Pseudo::kUnbounded:
    case Pseudo::kVideoPersistent:
    case Pseudo::kVideoPersistentAncestor:
    case Pseudo::kIs:
    case Pseudo::kNot:
    case Pseudo::kWhere:
      return true;
    default:
      // :-webkit-any(), &, the scrollbar pseudo-classes, :current, @page's,
      // the structural ones and those that read the tree.
      return false;
  }
}

bool IsScrollbarPseudoClass(Pseudo type) {
  switch (type) {
    case Pseudo::kEnabled:
    case Pseudo::kDisabled:
    case Pseudo::kHover:
    case Pseudo::kActive:
    case Pseudo::kHorizontal:
    case Pseudo::kVertical:
    case Pseudo::kDecrement:
    case Pseudo::kIncrement:
    case Pseudo::kStart:
    case Pseudo::kEnd:
    case Pseudo::kDoubleButton:
    case Pseudo::kSingleButton:
    case Pseudo::kNoButton:
    case Pseudo::kCornerPresent:
    case Pseudo::kWindowInactive:
      return true;
    default:
      return false;
  }
}

bool IsUserActionPseudoClass(Pseudo type) {
  switch (type) {
    case Pseudo::kHover:
    case Pseudo::kFocus:
    case Pseudo::kFocusVisible:
    case Pseudo::kFocusWithin:
    case Pseudo::kActive:
      return true;
    default:
      return false;
  }
}

// Blink's IsPseudoClassValidAfterPseudoElement().
bool IsPseudoClassValidAfterPseudoElement(Pseudo pseudo_class,
                                          Pseudo pseudo_element,
                                          const CssSelectorFeatures& features) {
  if (IsUserActionPseudoClass(pseudo_class) &&
      (pseudo_element == Pseudo::kScrollButton ||
       pseudo_element == Pseudo::kScrollMarker)) {
    return true;
  }
  switch (pseudo_element) {
    case Pseudo::kResizer:
    case Pseudo::kScrollbar:
    case Pseudo::kScrollbarCorner:
    case Pseudo::kScrollbarButton:
    case Pseudo::kScrollbarThumb:
    case Pseudo::kScrollbarTrack:
    case Pseudo::kScrollbarTrackPiece:
      return IsScrollbarPseudoClass(pseudo_class);
    case Pseudo::kSelection:
      return pseudo_class == Pseudo::kWindowInactive;
    case Pseudo::kWebKitCustomElement:
    case Pseudo::kBlinkInternalElement:
    case Pseudo::kFileSelectorButton:
      return IsUserActionPseudoClass(pseudo_class);
    case Pseudo::kViewTransitionGroup:
    case Pseudo::kViewTransitionGroupChildren:
    case Pseudo::kViewTransitionImagePair:
    case Pseudo::kViewTransitionOld:
    case Pseudo::kViewTransitionNew:
      return pseudo_class == Pseudo::kOnlyChild;
    case Pseudo::kSearchText:
      return pseudo_class == Pseudo::kCurrent;
    case Pseudo::kScrollMarkerGroup:
      return pseudo_class == Pseudo::kFocusWithin ||
             pseudo_class == Pseudo::kHover;
    case Pseudo::kScrollMarker:
      return pseudo_class == Pseudo::kTargetCurrent ||
             pseudo_class == Pseudo::kTargetBefore ||
             pseudo_class == Pseudo::kTargetAfter;
    case Pseudo::kScrollButton:
      return pseudo_class == Pseudo::kDisabled ||
             pseudo_class == Pseudo::kEnabled;
    case Pseudo::kAfter:
    case Pseudo::kBefore:
    case Pseudo::kMarker:
      return pseudo_class == Pseudo::kHover &&
             features.pseudo_elements_hoverable;
    default:
      return false;
  }
}

// Blink's IsSimpleSelectorValidAfterPseudoElement().
bool IsSimpleSelectorValidAfterPseudoElement(
    const CssSimpleSelector& selector,
    Pseudo pseudo_element,
    const CssSelectorFeatures& features) {
  switch (pseudo_element) {
    case Pseudo::kColumn:
      return selector.pseudo_type == Pseudo::kScrollMarker;
    case Pseudo::kUnknown:
      return true;
    case Pseudo::kAfter:
    case Pseudo::kBefore:
      if (selector.pseudo_type == Pseudo::kMarker && features.marker_nested) {
        return true;
      }
      break;
    case Pseudo::kSlotted:
      if (IsTreeAbidingPseudoElement(selector)) {
        return true;
      }
      break;
    default:
      break;
  }
  if ((pseudo_element == Pseudo::kPart ||
       IsElementBackedPseudoElement(pseudo_element)) &&
      IsAllowedAfterPart(selector)) {
    return true;
  }
  if (selector.match != Match::kPseudoClass) {
    return false;
  }
  switch (selector.pseudo_type) {
    case Pseudo::kIs:
    case Pseudo::kWhere:
    case Pseudo::kNot:
      return true;
    default:
      return IsPseudoClassValidAfterPseudoElement(selector.pseudo_type,
                                                  pseudo_element, features);
  }
}

// Blink's IsPseudoClassValidWithinHasArgument().
bool IsPseudoClassValidWithinHasArgument(const CssSimpleSelector& selector) {
  switch (selector.pseudo_type) {
    case Pseudo::kHas:
    case Pseudo::kOverscrollClosed:
    case Pseudo::kOverscrollOpen:
      return false;
    default:
      return true;
  }
}

// Blink's IsScrollButtonDirectionKeyword().
bool IsScrollButtonDirection(std::u16string_view ident) {
  for (const std::string_view keyword :
       {"up", "down", "left", "right", "block-start", "block-end",
        "inline-start", "inline-end"}) {
    if (EqualsIgnoringASCIICase(ident, keyword)) {
      return true;
    }
  }
  return false;
}

// Blink's ExtractCompoundFlags(): whether `compound` holds a pseudo-element,
// which no compound may follow. The style sheets of media controls have some
// follow one, such as
// video::-webkit-media-text-track-region-container.scrolling.
bool HasPseudoElementForRightmostCompound(const CssCompoundSelector& compound,
                                          bool ua_sheet) {
  return std::ranges::any_of(
      compound.simples, [ua_sheet](const CssSimpleSelector& simple) {
        return simple.match == Match::kPseudoElement &&
               !(ua_sheet &&
                 simple.pseudo_type == Pseudo::kWebKitCustomElement);
      });
}

CssRelation ToRelative(CssRelation relation) {
  switch (relation) {
    case CssRelation::kChild:
      return CssRelation::kRelativeChild;
    case CssRelation::kDirectAdjacent:
      return CssRelation::kRelativeDirectAdjacent;
    case CssRelation::kIndirectAdjacent:
      return CssRelation::kRelativeIndirectAdjacent;
    default:
      return CssRelation::kRelativeDescendant;
  }
}

// The pseudo-elements of Blink's FeatureForWebKitCustomPseudoElement(), sorted:
// those that it counts the uses of, which are those that it knows.
constexpr std::string_view kKnownWebkitPseudoElements[] = {
    "-internal-media-controls-overlay-cast-button",
    "-webkit-calendar-picker-indicator",
    "-webkit-color-swatch",
    "-webkit-color-swatch-wrapper",
    "-webkit-date-and-time-value",
    "-webkit-datetime-edit",
    "-webkit-datetime-edit-ampm-field",
    "-webkit-datetime-edit-day-field",
    "-webkit-datetime-edit-fields-wrapper",
    "-webkit-datetime-edit-hour-field",
    "-webkit-datetime-edit-millisecond-field",
    "-webkit-datetime-edit-minute-field",
    "-webkit-datetime-edit-month-field",
    "-webkit-datetime-edit-second-field",
    "-webkit-datetime-edit-text",
    "-webkit-datetime-edit-week-field",
    "-webkit-datetime-edit-year-field",
    "-webkit-file-upload-button",
    "-webkit-inner-spin-button",
    "-webkit-input-placeholder",
    "-webkit-media-controls",
    "-webkit-media-controls-current-time-display",
    "-webkit-media-controls-enclosure",
    "-webkit-media-controls-fullscreen-button",
    "-webkit-media-controls-mute-button",
    "-webkit-media-controls-overlay-enclosure",
    "-webkit-media-controls-overlay-play-button",
    "-webkit-media-controls-panel",
    "-webkit-media-controls-play-button",
    "-webkit-media-controls-time-remaining-display",
    "-webkit-media-controls-timeline",
    "-webkit-media-controls-timeline-container",
    "-webkit-media-controls-toggle-closed-captions-button",
    "-webkit-media-controls-volume-slider",
    "-webkit-media-slider-container",
    "-webkit-media-slider-thumb",
    "-webkit-media-text-track-container",
    "-webkit-media-text-track-display",
    "-webkit-media-text-track-region",
    "-webkit-media-text-track-region-container",
    "-webkit-meter-bar",
    "-webkit-meter-even-less-good-value",
    "-webkit-meter-inner-element",
    "-webkit-meter-optimum-value",
    "-webkit-meter-suboptimum-value",
    "-webkit-progress-bar",
    "-webkit-progress-inner-element",
    "-webkit-progress-value",
    "-webkit-search-cancel-button",
    "-webkit-slider-container",
    "-webkit-slider-runnable-track",
    "-webkit-slider-thumb",
    "-webkit-textfield-decoration-container",
    "cue",
};

static_assert(std::ranges::is_sorted(kKnownWebkitPseudoElements));

// Blink's ContainsUnknownWebkitPseudoElements().
bool ContainsUnknownWebkitPseudoElement(const CssComplexSelector& complex) {
  for (const CssCompoundSelector& compound : complex.compounds) {
    for (const CssSimpleSelector& simple : compound.simples) {
      if (simple.pseudo_type == Pseudo::kWebKitCustomElement &&
          !std::ranges::binary_search(
              kKnownWebkitPseudoElements,
              std::string_view(base::UTF16ToUTF8(simple.name)))) {
        return true;
      }
    }
  }
  return false;
}

class Parser {
 public:
  Parser(const CssSelectorParserContext& context,
         scoped_refptr<const CssSelectorList> parent)
      : context_(context),
        features_(context.features),
        parent_(std::move(parent)) {}

  // Blink's CSSSelectorParser::ParseSelector().
  scoped_refptr<CssSelectorList> ParseSelector(CssTokenStream& stream,
                                               CssNestingType nesting_type) {
    stream.ConsumeWhitespace();
    scoped_refptr<CssSelectorList> list =
        ConsumeComplexSelectorList(stream, nesting_type);
    if (!list || !stream.AtEnd()) {
      return nullptr;
    }
    return list;
  }

  // Blink's CSSSelectorParser::ConsumeSelector().
  scoped_refptr<CssSelectorList> ConsumeSelector(
      CssTokenStream& stream,
      CssNestingType nesting_type,
      bool semicolon_aborts_nested_selector) {
    stream.ConsumeWhitespace();
    auto list = base::MakeRefCounted<CssSelectorList>();
    const bool semicolon_aborts = semicolon_aborts_nested_selector &&
                                  nesting_type != CssNestingType::kNone;
    while (true) {
      std::optional<CssComplexSelector> complex =
          ConsumeComplexSelector(stream, nesting_type);
      if (!complex || failed_parsing_ || !AtEndOfComplexSelector(stream)) {
        if (semicolon_aborts) {
          stream.SkipUntilPeekedTypeIs<CssTokenType::kLeftBrace,
                                       CssTokenType::kComma,
                                       CssTokenType::kSemicolon>();
        } else {
          stream.SkipUntilPeekedTypeIs<CssTokenType::kLeftBrace,
                                       CssTokenType::kComma>();
        }
        return nullptr;
      }
      list->complexes.push_back(std::move(*complex));
      if (stream.AtEnd() || stream.Peek().type == CssTokenType::kLeftBrace) {
        return list;
      }
      stream.ConsumeIncludingWhitespace();  // The comma.
    }
  }

  // Blink's CSSSelectorParser::ParseScopeBoundary().
  scoped_refptr<CssSelectorList> ConsumeScopeBoundary(
      CssTokenStream& stream,
      CssNestingType nesting_type) {
    const DisallowPseudoElementsScope disallow(*this);
    scoped_refptr<CssSelectorList> list =
        ConsumeSelector(stream, nesting_type,
                        /*semicolon_aborts_nested_selector=*/false);
    return stream.AtEnd() ? list : nullptr;
  }

  // Blink's CSSSelectorParser::SupportsComplexSelector().
  bool SupportsComplexSelector(CssTokenStream& stream) {
    stream.ConsumeWhitespace();
    in_supports_parsing_ = true;
    const std::optional<CssComplexSelector> complex =
        ConsumeComplexSelector(stream, CssNestingType::kNone);
    return complex && !failed_parsing_ && stream.AtEnd() &&
           !ContainsUnknownWebkitPseudoElement(*complex);
  }

  // What is left of `stream` as one pseudo-element, or nothing.
  std::optional<CssSimpleSelector> ConsumeOnlyPseudoElement(
      CssTokenStream& stream) {
    CssSimpleSelector selector(Match::kPseudoClass);
    if (!ConsumePseudo(stream, selector) || !stream.AtEnd() ||
        selector.match != Match::kPseudoElement) {
      return std::nullopt;
    }
    return selector;
  }

 private:
  // Blink's DisallowPseudoElementsScope.
  class DisallowPseudoElementsScope {
   public:
    explicit DisallowPseudoElementsScope(Parser& parser)
        : reset_(&parser.disallow_pseudo_elements_, true) {}

   private:
    base::AutoReset<bool> reset_;
  };

  // Null, or a list of one complex selector or more.
  scoped_refptr<CssSelectorList> ConsumeComplexSelectorList(
      CssTokenStream& stream,
      CssNestingType nesting_type = CssNestingType::kNone) {
    auto list = base::MakeRefCounted<CssSelectorList>();
    std::optional<CssComplexSelector> complex =
        ConsumeComplexSelector(stream, nesting_type);
    if (!complex) {
      return nullptr;
    }
    list->complexes.push_back(std::move(*complex));
    while (!stream.AtEnd() && stream.Peek().type == CssTokenType::kComma) {
      stream.Consume();
      stream.ConsumeWhitespace();
      complex = ConsumeComplexSelector(stream, nesting_type);
      if (!complex) {
        return nullptr;
      }
      list->complexes.push_back(std::move(*complex));
    }
    if (failed_parsing_) {
      return nullptr;
    }
    return list;
  }

  // Null, or a list of compounds, as ::slotted() and :host() take.
  scoped_refptr<CssSelectorList> ConsumeCompoundSelectorList(
      CssTokenStream& stream) {
    auto list = base::MakeRefCounted<CssSelectorList>();
    while (true) {
      std::optional<CssCompoundSelector> compound =
          ConsumeCompoundSelector(stream);
      stream.ConsumeWhitespace();
      if (!compound) {
        return nullptr;
      }
      CssComplexSelector complex;
      complex.compounds.push_back(std::move(*compound));
      list->complexes.push_back(std::move(complex));
      if (stream.AtEnd() || stream.Peek().type != CssTokenType::kComma) {
        break;
      }
      stream.Consume();
      stream.ConsumeWhitespace();
    }
    if (failed_parsing_) {
      return nullptr;
    }
    return list;
  }

  scoped_refptr<CssSelectorList> ConsumeNestedSelectorList(
      CssTokenStream& stream) {
    if (inside_compound_pseudo_) {
      return ConsumeCompoundSelectorList(stream);
    }
    return ConsumeComplexSelectorList(stream);
  }

  // A list that drops the selectors that do not parse, as :is() and
  // :where() take, which may then be empty. One with a nesting selector or
  // :scope in it stays as a placeholder, so that the rule still refers to its
  // parent and serializes with it.
  scoped_refptr<CssSelectorList> ConsumeForgivingNestedSelectorList(
      CssTokenStream& stream) {
    if (inside_compound_pseudo_) {
      return ConsumeForgivingCompoundSelectorList(stream);
    }
    if (in_supports_parsing_) {
      return ConsumeComplexSelectorList(stream);
    }
    auto list = base::MakeRefCounted<CssSelectorList>();
    // Whether the list is empty or ends in a comma.
    bool has_trailing_empty_argument = true;
    while (!stream.AtEnd()) {
      base::AutoReset<bool> reset_failure(&failed_parsing_, false);
      const CssTokenStream::State state = stream.Save();
      std::optional<CssComplexSelector> complex =
          ConsumeComplexSelector(stream, CssNestingType::kNone);
      if (complex && !failed_parsing_ && AtEndOfComplexSelector(stream)) {
        list->complexes.push_back(std::move(*complex));
      } else {
        stream.EnsureLookAhead();
        stream.Restore(state);
        AddPlaceholderSelectorIfNeeded(stream, *list);
      }
      if (stream.Peek().type != CssTokenType::kComma) {
        has_trailing_empty_argument = false;
        break;
      }
      stream.Consume();
      stream.ConsumeWhitespace();
    }
    if (has_trailing_empty_argument) {
      AddInvalidSelector(u"", *list);
    }
    return list;
  }

  // Consumes up to the next comma of this level or the end of the block, and
  // says what the tokens nest in.
  static CssNestingType ConsumeUntilCommaAndFindNestingType(
      CssTokenStream& stream) {
    CssNestingType nesting_type = CssNestingType::kNone;
    bool after_colon = false;
    while (!stream.AtEnd()) {
      const CssToken& token = stream.Peek();
      if (token.block_type == CssBlockType::kBlockStart) {
        CssTokenStream::BlockGuard guard(stream);
        while (!stream.AtEnd()) {
          nesting_type = std::max(nesting_type,
                                  ConsumeUntilCommaAndFindNestingType(stream));
          if (!stream.AtEnd()) {
            stream.Consume();  // The comma.
          }
        }
        continue;
      }
      if (token.type == CssTokenType::kComma) {
        break;
      }
      if (IsDelimiter(token, '&')) {
        nesting_type = std::max(nesting_type, CssNestingType::kNesting);
      }
      if (after_colon && token.type == CssTokenType::kIdent &&
          EqualsIgnoringASCIICase(token.value, "scope")) {
        // Also after &, as in Blink.
        nesting_type = CssNestingType::kScope;
      }
      after_colon = token.type == CssTokenType::kColon;
      stream.Consume();
    }
    return nesting_type;
  }

  // Goes to the end of an argument that does not parse, and keeps its text if
  // it refers to a parent.
  NOINLINE void AddPlaceholderSelectorIfNeeded(CssTokenStream& stream,
                                               CssSelectorList& list) const {
    const size_t start = stream.LookAheadOffset();
    const CssNestingType nesting_type =
        ConsumeUntilCommaAndFindNestingType(stream);
    stream.EnsureLookAhead();
    const std::u16string_view text =
        stream.StringRangeAt(start, stream.LookAheadOffset() - start);
    if (nesting_type != CssNestingType::kNone) {
      list.complexes.emplace_back(CssSimpleSelector::Unparsed(
          nesting_type, std::u16string(StripWhitespace(text))));
    } else {
      AddInvalidSelector(text, list);
    }
  }

  // Keeps an argument that does not parse, for its text alone, where Chrome's
  // experimental SerializeInvalidSelectorsInForgivingSelectorList has it.
  NOINLINE void AddInvalidSelector(std::u16string_view text,
                                   CssSelectorList& list) const {
    if (features_->serialize_invalid_selectors) {
      list.complexes.emplace_back(CssSimpleSelector::Unparsed(
          CssNestingType::kNone, std::u16string(StripWhitespace(text))));
    }
  }

  scoped_refptr<CssSelectorList> ConsumeForgivingCompoundSelectorList(
      CssTokenStream& stream) {
    if (in_supports_parsing_) {
      return ConsumeCompoundSelectorList(stream);
    }
    auto list = base::MakeRefCounted<CssSelectorList>();
    bool has_trailing_empty_argument = true;
    while (!stream.AtEnd()) {
      base::AutoReset<bool> reset_failure(&failed_parsing_, false);
      const size_t start = stream.LookAheadOffset();
      std::optional<CssCompoundSelector> compound =
          ConsumeCompoundSelector(stream);
      stream.ConsumeWhitespace();
      if (!compound) {
        failed_parsing_ = true;
      }
      if (failed_parsing_ ||
          (!stream.AtEnd() && stream.Peek().type != CssTokenType::kComma)) {
        stream.SkipUntilPeekedTypeIs<CssTokenType::kComma>();
        stream.EnsureLookAhead();
        AddInvalidSelector(
            stream.StringRangeAt(start, stream.LookAheadOffset() - start),
            *list);
      } else {
        CssComplexSelector complex;
        complex.compounds.push_back(std::move(*compound));
        list->complexes.push_back(std::move(complex));
      }
      if (stream.AtEnd()) {
        has_trailing_empty_argument = false;
        break;
      }
      stream.Consume();
      stream.ConsumeWhitespace();
    }
    if (has_trailing_empty_argument) {
      AddInvalidSelector(u"", *list);
    }
    return list;
  }

  // The relative selectors of :has().
  scoped_refptr<CssSelectorList> ConsumeRelativeSelectorList(
      CssTokenStream& stream) {
    auto list = base::MakeRefCounted<CssSelectorList>();
    std::optional<CssComplexSelector> complex = ConsumeRelativeSelector(stream);
    if (!complex) {
      return nullptr;
    }
    list->complexes.push_back(std::move(*complex));
    while (!stream.AtEnd() && stream.Peek().type == CssTokenType::kComma) {
      stream.Consume();
      stream.ConsumeWhitespace();
      complex = ConsumeRelativeSelector(stream);
      if (!complex) {
        return nullptr;
      }
      list->complexes.push_back(std::move(*complex));
    }
    if (failed_parsing_) {
      return nullptr;
    }
    // :has() may not follow a pseudo-element, nor be in a pseudo-class that
    // takes only compounds.
    if (inside_compound_pseudo_ ||
        restricting_pseudo_element_ != Pseudo::kUnknown) {
      return nullptr;
    }
    return list;
  }

  std::optional<CssComplexSelector> ConsumeRelativeSelector(
      CssTokenStream& stream) {
    CssComplexSelector complex;
    CssCompoundSelector anchor;
    CssSimpleSelector anchor_selector(Match::kPseudoClass);
    anchor_selector.pseudo_type = Pseudo::kRelativeAnchor;
    anchor_selector.name = u"-internal-relative-anchor";
    anchor_selector.is_implicit = true;
    anchor.simples.push_back(std::move(anchor_selector));
    complex.compounds.push_back(std::move(anchor));
    CssRelation relation = ToRelative(ConsumeCombinator(stream));
    if (!ConsumePartialComplexSelector(stream, relation,
                                       /*previous_has_pseudo_element=*/false,
                                       complex)) {
      return std::nullopt;
    }
    return complex;
  }

  static bool AtEndOfComplexSelector(CssTokenStream& stream) {
    const CssToken& token = stream.Peek();
    return stream.AtEnd() || token.type == CssTokenType::kLeftBrace ||
           token.type == CssTokenType::kComma;
  }

  // Blink's CreateImplicitAnchor(): what a nested selector that names no
  // parent is relative to.
  CssSimpleSelector CreateImplicitAnchor(CssNestingType nesting_type) const {
    if (nesting_type == CssNestingType::kNesting) {
      return CssSimpleSelector::Nesting(parent_, /*is_implicit=*/true);
    }
    CHECK(nesting_type == CssNestingType::kScope);
    CssSimpleSelector scope(Match::kPseudoClass);
    scope.pseudo_type = Pseudo::kScope;
    scope.name = u"scope";
    scope.is_implicit = true;
    return scope;
  }

  // A nested selector that starts with a combinator, such as "> .a" for
  // "& > .a".
  NOINLINE std::optional<CssComplexSelector> ConsumeNestedRelativeSelector(
      CssTokenStream& stream,
      CssNestingType nesting_type) {
    CssComplexSelector complex(CreateImplicitAnchor(nesting_type));
    const CssRelation relation = ConsumeCombinator(stream);
    if (!ConsumePartialComplexSelector(stream, relation,
                                       /*previous_has_pseudo_element=*/false,
                                       complex)) {
      return std::nullopt;
    }
    return complex;
  }

  std::optional<CssComplexSelector> ConsumeComplexSelector(
      CssTokenStream& stream,
      CssNestingType nesting_type) {
    if (nesting_type != CssNestingType::kNone && PeekIsCombinator(stream)) {
      return ConsumeNestedRelativeSelector(stream, nesting_type);
    }
    std::optional<CssCompoundSelector> compound =
        ConsumeCompoundSelector(stream);
    if (!compound) {
      return std::nullopt;
    }
    CssComplexSelector complex;
    const bool has_pseudo_element =
        HasPseudoElementForRightmostCompound(*compound, context_->ua_sheet);
    complex.compounds.push_back(std::move(*compound));
    CssRelation relation = ConsumeCombinator(stream);
    if (relation != CssRelation::kNone &&
        !ConsumePartialComplexSelector(stream, relation, has_pseudo_element,
                                       complex)) {
      return std::nullopt;
    }
    // A nested selector without & is relative to it as a descendant, and one
    // of @scope without & or :scope to :scope.
    if (nesting_type != CssNestingType::kNone &&
        complex.NestingType() < nesting_type) {
      PrependImplicitAnchor(nesting_type, complex);
    }
    return complex;
  }

  NOINLINE void PrependImplicitAnchor(CssNestingType nesting_type,
                                      CssComplexSelector& complex) const {
    CssCompoundSelector anchor;
    anchor.simples.push_back(CreateImplicitAnchor(nesting_type));
    complex.compounds.front().relation = CssRelation::kDescendant;
    complex.compounds.insert(complex.compounds.begin(), std::move(anchor));
  }

  bool ConsumePartialComplexSelector(CssTokenStream& stream,
                                     CssRelation relation,
                                     bool previous_has_pseudo_element,
                                     CssComplexSelector& complex) {
    do {
      std::optional<CssCompoundSelector> compound =
          ConsumeCompoundSelector(stream);
      if (!compound) {
        // A combinator with nothing after it, such as "a >", does not parse,
        // but whitespace at the end is no combinator.
        return relation == CssRelation::kDescendant;
      }
      compound->relation = relation;
      if (previous_has_pseudo_element) {
        // Nothing may follow a compound with a pseudo-element.
        return false;
      }
      previous_has_pseudo_element =
          HasPseudoElementForRightmostCompound(*compound, context_->ua_sheet);
      complex.compounds.push_back(std::move(*compound));
    } while ((relation = ConsumeCombinator(stream)) != CssRelation::kNone);
    return true;
  }

  static bool PeekIsCombinator(CssTokenStream& stream) {
    stream.ConsumeWhitespace();
    const CssToken& token = stream.Peek();
    return IsDelimiter(token, '+') || IsDelimiter(token, '~') ||
           IsDelimiter(token, '>');
  }

  // Blink's ConsumeCombinator(): kNone where Blink gives kSubSelector.
  static CssRelation ConsumeCombinator(CssTokenStream& stream) {
    CssRelation fallback = CssRelation::kNone;
    while (stream.Peek().type == CssTokenType::kWhitespace) {
      stream.Consume();
      fallback = CssRelation::kDescendant;
    }
    const CssToken& token = stream.Peek();
    if (token.type != CssTokenType::kDelimiter) {
      return fallback;
    }
    CssRelation relation;
    switch (token.delimiter) {
      case '+':
        relation = CssRelation::kDirectAdjacent;
        break;
      case '~':
        relation = CssRelation::kIndirectAdjacent;
        break;
      case '>':
        relation = CssRelation::kChild;
        break;
      default:
        return fallback;
    }
    stream.ConsumeIncludingWhitespace();
    return relation;
  }

  // What a prefix names, with the URI for kUri alone.
  struct ResolvedNamespace {
    explicit ResolvedNamespace(Namespace name_space) : name_space(name_space) {}
    // A rule can give "*" for any namespace, and an empty URI for none.
    explicit ResolvedNamespace(const CssNamespaceUri& declared)
        : name_space(declared->data == u"*"   ? Namespace::kAny
                     : declared->data.empty() ? Namespace::kNone
                                              : Namespace::kUri) {
      if (name_space == Namespace::kUri) {
        uri = declared;
      }
    }

    bool operator==(const ResolvedNamespace& other) const {
      return name_space == other.name_space &&
             (uri == other.uri ||
              (uri && other.uri && uri->data == other.uri->data));
    }

    Namespace name_space;
    CssNamespaceUri uri;
  };

  // Any namespace, without a @namespace rule for it.
  ResolvedNamespace DefaultNamespace() const {
    if (!context_->namespaces || ignore_default_namespace_ ||
        !context_->namespaces->DefaultNamespace()) {
      return ResolvedNamespace(Namespace::kAny);
    }
    return ResolvedNamespace(context_->namespaces->DefaultNamespace());
  }

  // What `prefix` names, or nullopt for a prefix that no @namespace rule
  // declares.
  std::optional<ResolvedNamespace> DetermineNamespace(
      const std::optional<std::u16string>& prefix) const {
    if (!prefix) {
      return DefaultNamespace();
    }
    if (prefix->empty()) {
      return ResolvedNamespace(Namespace::kNone);
    }
    if (*prefix == u"*") {
      return ResolvedNamespace(Namespace::kAny);
    }
    const CssNamespaceUri uri =
        context_->namespaces ? context_->namespaces->UriFromPrefix(*prefix)
                             : nullptr;
    if (!uri) {
      return std::nullopt;
    }
    return ResolvedNamespace(uri);
  }

  static void SetNamespace(CssSimpleSelector& selector,
                           std::optional<std::u16string> prefix,
                           ResolvedNamespace resolved) {
    selector.namespace_prefix = std::move(prefix);
    selector.name_space = resolved.name_space;
    selector.namespace_uri = std::move(resolved.uri);
  }

  // Blink's PrependTypeSelectorIfNeeded(): puts the type selector before the
  // other selectors of `compound`, if there is any, and "*" of the default
  // namespace if there is none. "*" of any namespace stays out, but alone and
  // before :host, which never matches with it.
  NOINLINE void PrependTypeSelectorIfNeeded(
      std::optional<std::u16string> namespace_prefix,
      bool has_q_name,
      std::u16string element_name,
      CssCompoundSelector& compound) {
    if (!has_q_name && DefaultNamespace().name_space == Namespace::kAny) {
      // Blink puts "*" before a pseudo-element such as ::part() here, for the
      // combinator that it has between the two.
      return;
    }
    std::optional<ResolvedNamespace> resolved =
        DetermineNamespace(namespace_prefix);
    if (!resolved) {
      failed_parsing_ = true;
      return;
    }
    if (*resolved == DefaultNamespace()) {
      namespace_prefix.reset();
    }
    const bool is_universal = !namespace_prefix && element_name.empty();
    bool is_implicit = false;
    if (!compound.simples.empty()) {
      const bool is_host = compound.simples.front().IsHostPseudoClass();
      if (is_host && !has_q_name) {
        return;
      }
      if (is_universal && resolved->name_space == Namespace::kAny && !is_host) {
        return;
      }
      is_implicit = is_universal && !is_host;
    }
    CssSimpleSelector tag(Match::kTag);
    tag.name = std::move(element_name);
    tag.is_implicit = is_implicit;
    SetNamespace(tag, std::move(namespace_prefix), *std::move(resolved));
    compound.simples.insert(compound.simples.begin(), std::move(tag));
  }

  std::optional<CssCompoundSelector> ConsumeCompoundSelector(
      CssTokenStream& stream) {
    base::AutoReset<Pseudo> reset_restricting(&restricting_pseudo_element_,
                                              restricting_pseudo_element_);
    std::u16string element_name;
    std::optional<std::u16string> namespace_prefix;
    const bool has_q_name = ConsumeName(stream, element_name, namespace_prefix);
    if (context_->html_document) {
      element_name = base::ToLowerASCII(element_name);
    }
    // A type selector may not follow a pseudo-element, as in
    // "::part(x):is(div)".
    if (restricting_pseudo_element_ != Pseudo::kUnknown && has_q_name) {
      failed_parsing_ = true;
      return std::nullopt;
    }
    CssCompoundSelector compound;
    while (ConsumeSimpleSelector(stream, compound.simples)) {
      const CssSimpleSelector& simple = compound.simples.back();
      if (simple.match == Match::kPseudoElement) {
        restricting_pseudo_element_ = simple.pseudo_type;
      }
    }
    if (compound.simples.empty() && !has_q_name) {
      return std::nullopt;
    }
    // The default namespace does not count in an argument of :is() and the
    // like for a compound that is the selector's subject and names no type:
    // https://drafts.csswg.org/selectors/#matches
    base::AutoReset<bool> ignore_namespace(
        &ignore_default_namespace_,
        ignore_default_namespace_ ||
            (resist_default_namespace_ && !has_q_name &&
             AtEndIgnoringWhitespace(stream)));
    PrependTypeSelectorIfNeeded(std::move(namespace_prefix), has_q_name,
                                std::move(element_name), compound);
    if (compound.simples.empty()) {
      return std::nullopt;
    }
    return compound;
  }

  static bool AtEndIgnoringWhitespace(CssTokenStream& stream) {
    stream.EnsureLookAhead();
    const CssTokenStream::State state = stream.Save();
    stream.ConsumeWhitespace();
    const bool at_end = stream.AtEnd();
    stream.Restore(state);
    return at_end;
  }

  bool ConsumeSimpleSelector(CssTokenStream& stream,
                             std::vector<CssSimpleSelector>& simples) {
    const CssToken& token = stream.Peek();
    bool ok;
    if (token.type == CssTokenType::kHash) {
      ok = ConsumeId(stream, simples);
    } else if (IsDelimiter(token, '.')) {
      ok = ConsumeClass(stream, simples);
    } else if (token.type == CssTokenType::kLeftBracket) {
      ok = ConsumeAttribute(stream, simples);
    } else if (token.type == CssTokenType::kColon) {
      ok = ConsumePseudo(stream, simples);
    } else if (IsDelimiter(token, '&')) {
      stream.Consume();
      simples.push_back(
          CssSimpleSelector::Nesting(parent_, /*is_implicit=*/false));
      ok = true;
    } else {
      return false;
    }
    if (!ok || (!context_->ua_sheet &&
                !IsSimpleSelectorValidAfterPseudoElement(
                    simples.back(), restricting_pseudo_element_, *features_))) {
      failed_parsing_ = true;
      return false;
    }
    return true;
  }

  // A type selector's or an attribute's name, empty for "*", with its namespace
  // prefix if it has one. Returns false, with nothing consumed after a "|" that
  // no name follows, if there is none.
  static bool ConsumeName(CssTokenStream& stream,
                          std::u16string& name,
                          std::optional<std::u16string>& namespace_prefix) {
    name.clear();
    namespace_prefix.reset();
    bool is_any = false;
    const CssToken& first = stream.Peek();
    if (first.type == CssTokenType::kIdent) {
      name = first.value;
      stream.Consume();
    } else if (IsDelimiter(first, '*')) {
      stream.Consume();
      is_any = true;
    } else if (IsDelimiter(first, '|')) {
      // An empty prefix, which the "|" below ends.
    } else {
      return false;
    }
    if (!IsDelimiter(stream.Peek(), '|')) {
      return true;
    }
    const CssTokenStream::State state = stream.Save();
    stream.Consume();
    namespace_prefix = is_any ? u"*" : name;
    const CssToken& next = stream.Peek();
    if (next.type == CssTokenType::kIdent) {
      name = next.value;
      stream.Consume();
    } else if (IsDelimiter(next, '*')) {
      stream.Consume();
      name.clear();
    } else {
      name.clear();
      namespace_prefix.reset();
      stream.Restore(state);
      return false;
    }
    return true;
  }

  // A name matches in any case in quirks mode, and serializes as written.
  void SetIdOrClassName(CssSimpleSelector& selector,
                        std::u16string name) const {
    if (context_->quirks_mode) {
      selector.name = base::ToLowerASCII(name);
      if (selector.name != name) {
        selector.value = std::move(name);
      }
    } else {
      selector.name = std::move(name);
    }
  }

  NOINLINE bool ConsumeId(CssTokenStream& stream,
                          std::vector<CssSimpleSelector>& simples) {
    if (stream.Peek().hash_type != CssHashType::kId) {
      return false;
    }
    CssSimpleSelector selector(Match::kId);
    SetIdOrClassName(selector, stream.Consume().value);
    simples.push_back(std::move(selector));
    return true;
  }

  NOINLINE bool ConsumeClass(CssTokenStream& stream,
                             std::vector<CssSimpleSelector>& simples) {
    stream.Consume();
    if (stream.Peek().type != CssTokenType::kIdent) {
      return false;
    }
    CssSimpleSelector selector(Match::kClass);
    SetIdOrClassName(selector, stream.Consume().value);
    simples.push_back(std::move(selector));
    return true;
  }

  NOINLINE bool ConsumeAttribute(CssTokenStream& stream,
                                 std::vector<CssSimpleSelector>& simples) {
    CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    std::u16string attribute_name;
    std::optional<std::u16string> namespace_prefix;
    if (!ConsumeName(stream, attribute_name, namespace_prefix)) {
      return false;
    }
    if (attribute_name.empty()) {
      return false;
    }
    stream.ConsumeWhitespace();
    if (context_->html_document) {
      attribute_name = base::ToLowerASCII(attribute_name);
    }
    std::optional<ResolvedNamespace> resolved =
        DetermineNamespace(namespace_prefix);
    if (!resolved) {
      return false;
    }
    CssSimpleSelector selector(Match::kAttributeSet);
    selector.name = std::move(attribute_name);
    // Without a prefix it matches attributes in no namespace, whatever the
    // default one is.
    const bool has_prefix = namespace_prefix.has_value();
    SetNamespace(selector, std::move(namespace_prefix),
                 has_prefix ? *std::move(resolved)
                            : ResolvedNamespace(Namespace::kNone));
    if (stream.AtEnd()) {
      simples.push_back(std::move(selector));
      return true;
    }
    selector.match = ConsumeAttributeMatch(stream);
    const CssToken& value = stream.Peek();
    if (value.type != CssTokenType::kIdent &&
        value.type != CssTokenType::kString) {
      return false;
    }
    selector.value = stream.ConsumeIncludingWhitespace().value;
    selector.attribute_case = ConsumeAttributeFlags(stream);
    if (!stream.AtEnd()) {
      return false;
    }
    simples.push_back(std::move(selector));
    return true;
  }

  Match ConsumeAttributeMatch(CssTokenStream& stream) {
    const CssToken& token = stream.Peek();
    Match match;
    switch (token.type) {
      case CssTokenType::kIncludeMatch:
        match = Match::kAttributeList;
        break;
      case CssTokenType::kDashMatch:
        match = Match::kAttributeHyphen;
        break;
      case CssTokenType::kPrefixMatch:
        match = Match::kAttributeBegin;
        break;
      case CssTokenType::kSuffixMatch:
        match = Match::kAttributeEnd;
        break;
      case CssTokenType::kSubstringMatch:
        match = Match::kAttributeContain;
        break;
      default:
        if (!IsDelimiter(token, '=')) {
          failed_parsing_ = true;
          return Match::kAttributeExact;
        }
        match = Match::kAttributeExact;
        break;
    }
    stream.ConsumeIncludingWhitespace();
    return match;
  }

  CssSimpleSelector::AttributeCase ConsumeAttributeFlags(
      CssTokenStream& stream) {
    if (stream.Peek().type != CssTokenType::kIdent) {
      return CssSimpleSelector::AttributeCase::kDefault;
    }
    const CssToken flag = stream.ConsumeIncludingWhitespace();
    if (EqualsIgnoringASCIICase(flag.value, "i")) {
      return CssSimpleSelector::AttributeCase::kInsensitive;
    }
    if (EqualsIgnoringASCIICase(flag.value, "s") &&
        features_->case_sensitive_selector) {
      return CssSimpleSelector::AttributeCase::kSensitive;
    }
    failed_parsing_ = true;
    return CssSimpleSelector::AttributeCase::kDefault;
  }

  // Blink's css_parsing_utils::ConsumeCustomIdent().
  std::optional<std::u16string> ConsumeCustomIdent(CssTokenStream& stream) {
    const CssToken& token = stream.Peek();
    if (token.type != CssTokenType::kIdent) {
      return std::nullopt;
    }
    for (const std::string_view keyword :
         {"inherit", "initial", "unset", "revert", "revert-layer", "default"}) {
      if (EqualsIgnoringASCIICase(token.value, keyword)) {
        return std::nullopt;
      }
    }
    if (features_->revert_rule &&
        EqualsIgnoringASCIICase(token.value, "revert-rule")) {
      return std::nullopt;
    }
    return stream.ConsumeIncludingWhitespace().value;
  }

  // One ident, then the end of the parentheses.
  static bool ConsumeOneIdent(CssTokenStream& stream,
                              CssSimpleSelector& selector) {
    const CssToken& ident = stream.Peek();
    if (ident.type != CssTokenType::kIdent) {
      return false;
    }
    selector.arguments.push_back(ident.value);
    stream.ConsumeIncludingWhitespace();
    return stream.AtEnd();
  }

  bool ConsumePseudo(CssTokenStream& stream,
                     std::vector<CssSimpleSelector>& simples) {
    if (ConsumePseudo(stream, simples.emplace_back(Match::kPseudoClass))) {
      return true;
    }
    simples.pop_back();
    return false;
  }

  // Selectors nest in each other through this, and Chrome takes some thousands
  // of levels, so it and what it calls on the way keep little on the stack.
  bool ConsumePseudo(CssTokenStream& stream, CssSimpleSelector& selector) {
    stream.Consume();
    int colons = 1;
    if (stream.Peek().type == CssTokenType::kColon) {
      stream.Consume();
      ++colons;
    }
    const CssToken& token = stream.Peek();
    if (token.type != CssTokenType::kIdent &&
        token.type != CssTokenType::kFunction) {
      return false;
    }
    if (colons == 2) {
      selector.match = Match::kPseudoElement;
    }
    const bool has_arguments = token.type == CssTokenType::kFunction;
    UpdatePseudoType(selector, token.value, has_arguments, context_->ua_sheet,
                     *features_);
    if (selector.match == Match::kPseudoElement && disallow_pseudo_elements_) {
      return false;
    }
    if (is_inside_has_argument_ &&
        !IsPseudoClassValidWithinHasArgument(selector)) {
      return false;
    }
    if (!has_arguments) {
      stream.Consume();
      if (selector.pseudo_type == Pseudo::kUnknown) {
        return false;
      }
      return true;
    }

    CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    if (selector.pseudo_type == Pseudo::kUnknown) {
      return false;
    }
    switch (selector.pseudo_type) {
      case Pseudo::kIs:
      case Pseudo::kWhere: {
        // Chrome's stable set lacks CSSLogicalCombinationPseudo, which would
        // let pseudo-elements in.
        DisallowPseudoElementsScope disallow(*this);
        base::AutoReset<bool> resist(&resist_default_namespace_, true);
        selector.selector_list = ConsumeForgivingNestedSelectorList(stream);
        if (!selector.selector_list || !stream.AtEnd()) {
          return false;
        }
        break;
      }
      case Pseudo::kHost:
      case Pseudo::kHostContext:
      case Pseudo::kAny:
      case Pseudo::kCue: {
        DisallowPseudoElementsScope disallow(*this);
        base::AutoReset<bool> inside_compound(&inside_compound_pseudo_, true);
        base::AutoReset<bool> ignore_namespace(
            &ignore_default_namespace_,
            ignore_default_namespace_ || selector.pseudo_type == Pseudo::kCue);
        selector.selector_list = ConsumeCompoundSelectorList(stream);
        if (!selector.selector_list || !stream.AtEnd()) {
          return false;
        }
        if (selector.selector_list->complexes.size() != 1 &&
            (selector.pseudo_type == Pseudo::kHost ||
             selector.pseudo_type == Pseudo::kHostContext)) {
          return false;
        }
        break;
      }
      case Pseudo::kHas: {
        DisallowPseudoElementsScope disallow(*this);
        base::AutoReset<bool> resist(&resist_default_namespace_, true);
        base::AutoReset<bool> inside_has(&is_inside_has_argument_, true);
        selector.selector_list = ConsumeRelativeSelectorList(stream);
        if (!selector.selector_list || !stream.AtEnd()) {
          return false;
        }
        break;
      }
      case Pseudo::kNot: {
        DisallowPseudoElementsScope disallow(*this);
        base::AutoReset<bool> resist(&resist_default_namespace_, true);
        selector.selector_list = ConsumeNestedSelectorList(stream);
        if (!selector.selector_list || !stream.AtEnd()) {
          return false;
        }
        break;
      }
      case Pseudo::kSlotted: {
        DisallowPseudoElementsScope disallow(*this);
        base::AutoReset<bool> inside_compound(&inside_compound_pseudo_, true);
        std::optional<CssCompoundSelector> inner =
            ConsumeCompoundSelector(stream);
        stream.ConsumeWhitespace();
        if (!inner || !stream.AtEnd()) {
          return false;
        }
        auto list = base::MakeRefCounted<CssSelectorList>();
        list->complexes.emplace_back().compounds.push_back(std::move(*inner));
        selector.selector_list = std::move(list);
        break;
      }
      case Pseudo::kNthChild:
      case Pseudo::kNthLastChild:
      case Pseudo::kNthOfType:
      case Pseudo::kNthLastOfType: {
        if (!ConsumeANPlusB(stream, selector.nth_a, selector.nth_b)) {
          return false;
        }
        stream.ConsumeWhitespace();
        if (stream.AtEnd()) {
          break;
        }
        if (selector.pseudo_type != Pseudo::kNthChild &&
            selector.pseudo_type != Pseudo::kNthLastChild) {
          return false;
        }
        if (stream.Peek().type != CssTokenType::kIdent ||
            stream.Consume().value != u"of") {
          return false;
        }
        stream.ConsumeWhitespace();
        selector.selector_list = ConsumeComplexSelectorList(stream);
        if (!selector.selector_list) {
          return false;
        }
        stream.ConsumeWhitespace();
        if (!stream.AtEnd()) {
          return false;
        }
        break;
      }
      default:
        return ConsumePlainArguments(stream, selector);
    }
    return true;
  }

  // The arguments that hold no selector.
  NOINLINE bool ConsumePlainArguments(CssTokenStream& stream,
                                      CssSimpleSelector& selector) {
    switch (selector.pseudo_type) {
      case Pseudo::kPicker: {
        const CssToken& ident = stream.Peek();
        if (ident.type != CssTokenType::kIdent ||
            !EqualsIgnoringASCIICase(ident.value, "select")) {
          return false;
        }
        selector.arguments.push_back(u"select");
        stream.ConsumeIncludingWhitespace();
        if (!stream.AtEnd()) {
          return false;
        }
        break;
      }
      case Pseudo::kDir:
      case Pseudo::kState:
        if (!ConsumeOneIdent(stream, selector)) {
          return false;
        }
        break;
      case Pseudo::kPart:
        do {
          const CssToken& ident = stream.Peek();
          if (ident.type != CssTokenType::kIdent) {
            return false;
          }
          selector.arguments.push_back(ident.value);
          stream.ConsumeIncludingWhitespace();
        } while (!stream.AtEnd());
        break;
      case Pseudo::kActiveViewTransitionType:
        while (true) {
          const CssToken& ident = stream.Peek();
          if (ident.type != CssTokenType::kIdent) {
            return false;
          }
          selector.arguments.push_back(ident.value);
          stream.ConsumeIncludingWhitespace();
          if (stream.AtEnd()) {
            break;
          }
          if (stream.Peek().type != CssTokenType::kComma) {
            return false;
          }
          stream.ConsumeIncludingWhitespace();
          if (stream.AtEnd()) {
            return false;
          }
        }
        break;
      case Pseudo::kViewTransitionGroup:
      case Pseudo::kViewTransitionGroupChildren:
      case Pseudo::kViewTransitionImagePair:
      case Pseudo::kViewTransitionOld:
      case Pseudo::kViewTransitionNew:
        if (!ConsumeViewTransitionArguments(stream, selector)) {
          return false;
        }
        break;
      case Pseudo::kLang:
        if (!ConsumeLangArguments(stream, selector)) {
          return false;
        }
        break;
      case Pseudo::kOverscrollAreaParent:
        // What follows the "*" does not count.
        if (!IsDelimiter(stream.Peek(), '*')) {
          return false;
        }
        selector.arguments.push_back(u"*");
        break;
      case Pseudo::kScrollButton: {
        const CssToken& ident = stream.Peek();
        if (ident.type == CssTokenType::kIdent) {
          if (!IsScrollButtonDirection(ident.value)) {
            return false;
          }
          selector.arguments.push_back(ident.value);
        } else if (IsDelimiter(ident, '*')) {
          selector.arguments.push_back(u"*");
        } else {
          return false;
        }
        stream.ConsumeIncludingWhitespace();
        if (!stream.AtEnd()) {
          return false;
        }
        break;
      }
      case Pseudo::kHighlight: {
        const CssToken& ident = stream.Peek();
        if (ident.type == CssTokenType::kIdent) {
          selector.arguments.push_back(ident.value);
        } else if (features_->highlight_universal && IsDelimiter(ident, '*')) {
          selector.arguments.emplace_back();
        } else {
          return false;
        }
        stream.ConsumeIncludingWhitespace();
        if (!stream.AtEnd()) {
          return false;
        }
        break;
      }
      default:
        // :link-to() needs RouteMatching, which Chrome's stable set lacks,
        // and a navigation location's parser.
        return false;
    }
    return true;
  }

  bool ConsumeLangArguments(CssTokenStream& stream,
                            CssSimpleSelector& selector) {
    if (!features_->lang_extended_ranges) {
      return ConsumeOneIdent(stream, selector);
    }
    while (!stream.AtEnd()) {
      const CssToken& range = stream.Peek();
      if (range.type != CssTokenType::kIdent &&
          range.type != CssTokenType::kString) {
        return false;
      }
      selector.arguments.push_back(range.value);
      stream.ConsumeIncludingWhitespace();
      if (!stream.AtEnd()) {
        if (stream.Peek().type != CssTokenType::kComma) {
          return false;
        }
        stream.ConsumeIncludingWhitespace();
        if (stream.AtEnd()) {
          return false;
        }
      }
    }
    return !selector.arguments.empty();
  }

  bool ConsumeViewTransitionArguments(CssTokenStream& stream,
                                      CssSimpleSelector& selector) {
    if (IsDelimiter(stream.Peek(), '.')) {
      selector.arguments.emplace_back();
    } else if (IsDelimiter(stream.Peek(), '*')) {
      selector.arguments.emplace_back();
      stream.Consume();
    } else if (std::optional<std::u16string> name =
                   ConsumeCustomIdent(stream)) {
      selector.arguments.push_back(std::move(*name));
    } else {
      return false;
    }
    while (!stream.AtEnd() && stream.Peek().type != CssTokenType::kWhitespace) {
      if (!IsDelimiter(stream.Peek(), '.')) {
        return false;
      }
      stream.Consume();
      std::optional<std::u16string> class_name = ConsumeCustomIdent(stream);
      if (!class_name) {
        return false;
      }
      selector.arguments.push_back(std::move(*class_name));
    }
    stream.ConsumeWhitespace();
    return stream.AtEnd();
  }

  // Blink's ConsumeANPlusB().
  static bool ConsumeANPlusB(CssTokenStream& stream, int& a, int& b) {
    if (stream.AtEnd() || stream.Peek().block_type != CssBlockType::kNotBlock) {
      return false;
    }
    const CssToken token = stream.Consume();
    if (token.type == CssTokenType::kNumber &&
        token.numeric_value_type == CssNumericValueType::kInteger) {
      a = 0;
      b = ClampToInt(token.numeric_value);
      return true;
    }
    if (token.type == CssTokenType::kIdent) {
      if (EqualsIgnoringASCIICase(token.value, "odd")) {
        a = 2;
        b = 1;
        return true;
      }
      if (EqualsIgnoringASCIICase(token.value, "even")) {
        a = 2;
        b = 0;
        return true;
      }
    }
    std::u16string n_string;
    if (IsDelimiter(token, '+') && stream.Peek().type == CssTokenType::kIdent) {
      a = 1;
      n_string = stream.Consume().value;
    } else if (token.type == CssTokenType::kDimension &&
               token.numeric_value_type == CssNumericValueType::kInteger) {
      a = ClampToInt(token.numeric_value);
      n_string = token.value;
    } else if (token.type == CssTokenType::kIdent) {
      if (!token.value.empty() && token.value[0] == '-') {
        a = -1;
        n_string = token.value.substr(1);
      } else {
        a = 1;
        n_string = token.value;
      }
    }
    stream.ConsumeWhitespace();
    if (n_string.empty() || (n_string[0] != 'n' && n_string[0] != 'N')) {
      return false;
    }
    if (n_string.size() > 1 && n_string[1] != '-') {
      return false;
    }
    if (n_string.size() > 2) {
      const std::optional<int> parsed =
          StringToIntStrict(std::u16string_view(n_string).substr(1));
      b = parsed.value_or(0);
      return parsed.has_value();
    }
    CssNumericSign sign =
        n_string.size() == 1 ? CssNumericSign::kNoSign : CssNumericSign::kMinus;
    if (sign == CssNumericSign::kNoSign &&
        stream.Peek().type == CssTokenType::kDelimiter) {
      const char32_t delimiter = stream.ConsumeIncludingWhitespace().delimiter;
      if (delimiter == '+') {
        sign = CssNumericSign::kPlus;
      } else if (delimiter == '-') {
        sign = CssNumericSign::kMinus;
      } else {
        return false;
      }
    }
    if (sign == CssNumericSign::kNoSign &&
        stream.Peek().type != CssTokenType::kNumber) {
      b = 0;
      return true;
    }
    const CssToken& b_token = stream.Peek();
    if (b_token.type != CssTokenType::kNumber ||
        b_token.numeric_value_type != CssNumericValueType::kInteger) {
      return false;
    }
    if ((b_token.numeric_sign == CssNumericSign::kNoSign) ==
        (sign == CssNumericSign::kNoSign)) {
      return false;
    }
    b = ClampToInt(b_token.numeric_value);
    stream.Consume();
    if (sign == CssNumericSign::kMinus) {
      b = b == std::numeric_limits<int>::min() ? std::numeric_limits<int>::max()
                                               : -b;
    }
    return true;
  }

  const raw_ref<const CssSelectorParserContext> context_;
  const raw_ref<const CssSelectorFeatures> features_;
  // The selectors of the rule that the selector is nested in.
  const scoped_refptr<const CssSelectorList> parent_;
  bool failed_parsing_ = false;
  bool disallow_pseudo_elements_ = false;
  bool inside_compound_pseudo_ = false;
  bool is_inside_has_argument_ = false;
  bool in_supports_parsing_ = false;
  bool resist_default_namespace_ = false;
  bool ignore_default_namespace_ = false;
  Pseudo restricting_pseudo_element_ = Pseudo::kUnknown;
};

}  // namespace

scoped_refptr<CssSelectorList> ParseCssSelectorList(
    std::u16string_view text,
    const CssSelectorParserContext& context,
    CssNestingType nesting_type,
    scoped_refptr<const CssSelectorList> parent) {
  CssTokenStream stream(text);
  return Parser(context, std::move(parent)).ParseSelector(stream, nesting_type);
}

scoped_refptr<CssSelectorList> ConsumeCssSelectorList(
    CssTokenStream& stream,
    const CssSelectorParserContext& context,
    CssNestingType nesting_type,
    scoped_refptr<const CssSelectorList> parent,
    bool semicolon_aborts_nested_selector) {
  return Parser(context, std::move(parent))
      .ConsumeSelector(stream, nesting_type, semicolon_aborts_nested_selector);
}

scoped_refptr<CssSelectorList> ConsumeCssScopeBoundary(
    CssTokenStream& stream,
    const CssSelectorParserContext& context,
    CssNestingType nesting_type,
    scoped_refptr<const CssSelectorList> parent) {
  return Parser(context, std::move(parent))
      .ConsumeScopeBoundary(stream, nesting_type);
}

bool SupportsComplexSelector(CssTokenStream& stream,
                             const CssSelectorParserContext& context) {
  return Parser(context, /*parent=*/nullptr).SupportsComplexSelector(stream);
}

CssPseudoElementArgument ParseCssPseudoElement(
    std::u16string_view text,
    const bindings::RuntimeFeatureSet& features) {
  const CssPseudoElementArgument invalid = {.is_valid = false};
  CssSelectorParserContext context;
  context.features = CssSelectorFeatures::From(features);
  {
    CssTokenStream stream(text);
    int colons = 0;
    while (colons < 2 && stream.Peek().type == CssTokenType::kColon) {
      stream.Consume();
      ++colons;
    }
    if (stream.Peek().type == CssTokenType::kIdent) {
      const std::u16string name = base::ToLowerASCII(stream.Consume().value);
      if (!base::IsStringASCII(name) ||
          stream.Peek().type != CssTokenType::kEndOfFile) {
        return invalid;
      }
      const Pseudo type =
          ParsePseudoType(name, /*has_arguments=*/false, context.features);
      switch (type) {
        case Pseudo::kBefore:
        case Pseudo::kAfter:
        case Pseudo::kFirstLetter:
        case Pseudo::kFirstLine:
          return {.type = type};
        case Pseudo::kWebKitCustomElement:
        case Pseudo::kBlinkInternalElement:
          if (colons == 2) {
            return {};
          }
          break;
        default:
          break;
      }
    }
    if (colons != 2) {
      return colons == 1 ? invalid : CssPseudoElementArgument();
    }
  }
  CssTokenStream stream(text);
  std::optional<CssSimpleSelector> selector =
      Parser(context, /*parent=*/nullptr).ConsumeOnlyPseudoElement(stream);
  if (!selector) {
    return invalid;
  }
  switch (selector->pseudo_type) {
    // CSSSelector::GetPseudoId() has none for these.
    case Pseudo::kCue:
    case Pseudo::kPart:
    case Pseudo::kSlotted:
    case Pseudo::kWebKitCustomElement:
    case Pseudo::kBlinkInternalElement:
    // PseudoElement::IsWebExposed().
    case Pseudo::kOverscrollAreaParent:
      return invalid;
    case Pseudo::kScrollButton:
    case Pseudo::kHighlight:
      return {.type = selector->pseudo_type,
              .argument = std::move(selector->arguments.front())};
    case Pseudo::kViewTransitionGroup:
    case Pseudo::kViewTransitionGroupChildren:
    case Pseudo::kViewTransitionImagePair:
    case Pseudo::kViewTransitionOld:
    case Pseudo::kViewTransitionNew:
      // One name, and not "*".
      if (selector->arguments.size() != 1 ||
          selector->arguments.front().empty()) {
        return invalid;
      }
      return {.type = selector->pseudo_type,
              .argument = std::move(selector->arguments.front())};
    default:
      return {.type = selector->pseudo_type};
  }
}

// static
CssSelectorParserContext CssSelectorParserContext::From(
    const CssParserContext& context) {
  return {.html_document = context.IsHtmlDocument(),
          .quirks_mode = IsQuirksModeBehavior(context.mode()),
          .ua_sheet = IsUaSheetBehavior(context.mode()),
          .features = CssSelectorFeatures::From(context.features())};
}

// static
CssSelectorFeatures CssSelectorFeatures::From(
    const bindings::RuntimeFeatureSet& features) {
  using bindings::RuntimeFeature;
  CssSelectorFeatures result;
  result.media_element_pseudos =
      features.IsEnabled(RuntimeFeature::kCSSMediaElementPseudos);
  result.permission_elements =
      features.IsEnabled(RuntimeFeature::kGeolocationElement) ||
      features.IsEnabled(RuntimeFeature::kUserMediaElement) ||
      features.IsEnabled(RuntimeFeature::kInstallElement);
  result.pseudo_scroll_markers =
      features.IsEnabled(RuntimeFeature::kCSSPseudoScrollMarkers);
  result.scroll_marker_target_before_after =
      features.IsEnabled(RuntimeFeature::kCSSScrollMarkerTargetBeforeAfter);
  result.pseudo_scroll_buttons =
      features.IsEnabled(RuntimeFeature::kCSSPseudoScrollButtons);
  result.pseudo_column = features.IsEnabled(RuntimeFeature::kCSSPseudoColumn);
  result.search_text_highlight =
      features.IsEnabled(RuntimeFeature::kSearchTextHighlightPseudo);
  result.declarative_web_mcp =
      features.IsEnabled(RuntimeFeature::kDeclarativeWebMCP) &&
      features.IsEnabled(RuntimeFeature::kWebMCP);
  result.unbounded_element =
      features.IsEnabled(RuntimeFeature::kUnboundedElement);
  result.pseudo_has_slotted =
      features.IsEnabled(RuntimeFeature::kCSSPseudoHasSlotted);
  result.overscroll_areas =
      features.IsEnabled(RuntimeFeature::kOverscrollAreas);
  result.customizable_combobox =
      features.IsEnabled(RuntimeFeature::kCustomizableCombobox);
  result.filterable_select =
      features.IsEnabled(RuntimeFeature::kFilterableSelect);
  result.image_animation =
      features.IsEnabled(RuntimeFeature::kCSSImageAnimation);
  result.menu_elements = features.IsEnabled(RuntimeFeature::kMenuElements);
  result.navigation_source =
      features.IsEnabled(RuntimeFeature::kNavigationSourcePseudoClass);
  result.declarative_skeletons =
      features.IsEnabled(RuntimeFeature::kDeclarativeSkeletons);
  result.marker_nested =
      features.IsEnabled(RuntimeFeature::kCSSMarkerNestedPseudoElement);
  result.lang_extended_ranges =
      features.IsEnabled(RuntimeFeature::kCSSLangExtendedRanges);
  result.case_sensitive_selector =
      features.IsEnabled(RuntimeFeature::kCSSCaseSensitiveSelector);
  result.highlight_universal =
      features.IsEnabled(RuntimeFeature::kCSSCustomHighlightUniversalSelector);
  result.pseudo_elements_hoverable =
      features.IsEnabled(RuntimeFeature::kPseudoElementsHoverable);
  result.route_matching = features.IsEnabled(RuntimeFeature::kRouteMatching);
  result.revert_rule = features.IsEnabled(RuntimeFeature::kCSSRevertRule);
  result.serialize_invalid_selectors = features.IsEnabled(
      RuntimeFeature::kSerializeInvalidSelectorsInForgivingSelectorList);
  return result;
}

}  // namespace mitto
