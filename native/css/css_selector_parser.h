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
//
// The selector parser, as Blink's CSSSelectorParser parses the selector list of
// a style rule, and the one that querySelector(), matches() and closest() take:
// https://drafts.csswg.org/selectors/#parse-selector
//
// It reads the tokens of CSS Syntax's tokenizer through a CssTokenStream, as
// Blink's reads a CSSParserTokenStream, and follows Blink in what it takes:
// the pseudo-classes and pseudo-elements of Blink's tables that the
// runtime-enabled features it is given allow, forgiving lists in :is() and
// :where(), relative selectors in :has(), and Blink's limits on what may
// follow a pseudo-element. The namespace prefixes are those of the style sheet
// that the context names, and without one only "*" and the empty one resolve.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_selector_parser.cc
// Upstream: third_party/blink/renderer/core/css/css_selector.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/dom/pseudo_element.cc

#ifndef MITTO_CSS_CSS_SELECTOR_PARSER_H_
#define MITTO_CSS_CSS_SELECTOR_PARSER_H_

#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_namespaces.h"
#include "mitto/css/css_nesting_type.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

// The runtime-enabled features that decide which pseudo-classes and
// pseudo-elements parse and what follows them, as Chrome's stable set on
// Windows has them unless a Page's set says else.
struct CssSelectorFeatures {
  bool media_element_pseudos = false;  // CSSMediaElementPseudos
  // GeolocationElement, UserMediaElement or InstallElement, for :granted.
  bool permission_elements = true;
  bool pseudo_scroll_markers = true;              // CSSPseudoScrollMarkers
  bool scroll_marker_target_before_after = true;  // CSSScrollMarker...
  bool pseudo_scroll_buttons = true;              // CSSPseudoScrollButtons
  bool pseudo_column = true;                      // CSSPseudoColumn
  bool search_text_highlight = true;              // SearchTextHighlightPseudo
  // DeclarativeWebMCP and WebMCP, for :tool-form-active and
  // :tool-submit-active.
  bool declarative_web_mcp = false;
  bool unbounded_element = true;         // UnboundedElement
  bool pseudo_has_slotted = false;       // CSSPseudoHasSlotted
  bool overscroll_areas = false;         // OverscrollAreas
  bool customizable_combobox = false;    // CustomizableCombobox
  bool filterable_select = false;        // FilterableSelect
  bool image_animation = false;          // CSSImageAnimation
  bool menu_elements = false;            // MenuElements
  bool navigation_source = true;         // NavigationSourcePseudoClass
  bool declarative_skeletons = false;    // DeclarativeSkeletons
  bool marker_nested = true;             // CSSMarkerNestedPseudoElement
  bool lang_extended_ranges = false;     // CSSLangExtendedRanges
  bool case_sensitive_selector = false;  // CSSCaseSensitiveSelector
  bool highlight_universal = false;      // CSSCustomHighlightUniversalSelector
  bool pseudo_elements_hoverable = false;  // PseudoElementsHoverable
  bool route_matching = false;             // RouteMatching
  bool revert_rule = true;                 // CSSRevertRule
  // SerializeInvalidSelectorsInForgivingSelectorList
  bool serialize_invalid_selectors = false;

  static CssSelectorFeatures From(const bindings::RuntimeFeatureSet& features);
};

// What the document that a selector is for decides, as Blink's
// CSSParserContext has it for a document.
struct CssSelectorParserContext {
  // Type selectors and attribute names are put in lower case in an HTML
  // document.
  bool html_document = true;
  // IDs and classes are put in lower case in a document in quirks mode.
  bool quirks_mode = false;
  // A user agent style sheet may use internal pseudo-classes and
  // pseudo-elements, and put any simple selector after a pseudo-element.
  bool ua_sheet = false;
  CssSelectorFeatures features;
  // What the style sheet's @namespace rules declare, or null without a sheet.
  raw_ptr<const CssNamespaces> namespaces = nullptr;

  static CssSelectorParserContext From(const CssParserContext& context);
};

// Parses `text` as a selector list, or returns null if it is not one. In a
// rule nested in another, `nesting_type` says in which kind of rule, and
// `parent` has the selectors of the closest style rule around it, if any. A
// selector there is relative to the rule around it if it does not say where
// its & is.
scoped_refptr<CssSelectorList> ParseCssSelectorList(
    std::u16string_view text,
    const CssSelectorParserContext& context,
    CssNestingType nesting_type = CssNestingType::kNone,
    scoped_refptr<const CssSelectorList> parent = nullptr);

// Consumes the selector list before the block of a style rule. Returns null
// for one that does not parse, with the stream at the next top-level "{" or
// comma, or, with `semicolon_aborts_nested_selector` in a nested rule, at the
// next semicolon if that comes first.
scoped_refptr<CssSelectorList> ConsumeCssSelectorList(
    CssTokenStream& stream,
    const CssSelectorParserContext& context,
    CssNestingType nesting_type,
    scoped_refptr<const CssSelectorList> parent,
    bool semicolon_aborts_nested_selector);

// Consumes a boundary of @scope, a selector list that has no pseudo-element.
// Returns null for one that does not parse, with the stream anywhere.
scoped_refptr<CssSelectorList> ConsumeCssScopeBoundary(
    CssTokenStream& stream,
    const CssSelectorParserContext& context,
    CssNestingType nesting_type,
    scoped_refptr<const CssSelectorList> parent);

// Whether the rest of `stream` is one complex selector that CSS.supports()
// says is there, which no list that drops its unknown selectors and no
// -webkit- pseudo-element that Chrome does not know make it:
// https://drafts.csswg.org/css-conditional-4/#dfn-support-selector
bool SupportsComplexSelector(CssTokenStream& stream,
                             const CssSelectorParserContext& context);

// What the second argument of getComputedStyle() names.
struct CssPseudoElementArgument {
  // False for a text that is no pseudo-element that a page can ask for, which
  // has no style.
  bool is_valid = true;
  // kUnknown for the element itself.
  CssPseudoType type = CssPseudoType::kUnknown;
  // The name in the parentheses of ::highlight(), ::scroll-button() and the
  // view transition pseudo-elements.
  std::u16string argument;
};

// CSSSelectorParser::ParsePseudoElement(). As Chrome does, it takes those of
// CSS 2, such as ::before, with any number of colons, and one that starts with
// -webkit- as the element itself.
// https://drafts.csswg.org/cssom/#dom-window-getcomputedstyle
CssPseudoElementArgument ParseCssPseudoElement(
    std::u16string_view text,
    const bindings::RuntimeFeatureSet& features);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_SELECTOR_PARSER_H_
