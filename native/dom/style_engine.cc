// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
//           (C) 2004-2005 Allan Sandfeld Jensen (kde@carewolf.com)
// Copyright (C) 2006, 2007 Nicholas Shanks (webkit@nickshanks.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010, 2011, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2007, 2008 Eric Seidel <eric@webkit.org>
// Copyright (c) 2011, Code Aurora Forum. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2012 Google Inc. All rights reserved.
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/style_engine.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_resolver.cc
// Upstream: third_party/blink/renderer/core/css/style_recalc_context.cc
// Upstream: third_party/blink/renderer/core/css/post_style_update_scope.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.h
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_utils.cc

#include "mitto/dom/style_engine.h"

#include <algorithm>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/containers/adapters.h"
#include "base/containers/span.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/rand_util.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_parser.h"
#include "mitto/css/css_random_key.h"
#include "mitto/css/css_tokenizer.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/property_registration.h"
#include "mitto/css/property_registry.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/animation/animation_clock.h"
#include "mitto/dom/animation/css_animations.h"
#include "mitto/dom/animation/element_animations.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/css_font_selector.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/font_face.h"
#include "mitto/dom/font_face_cache.h"
#include "mitto/dom/font_face_set.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/out_of_flow_data.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/scoped_style_resolver.h"
#include "mitto/dom/script_forbidden_scope.h"
#include "mitto/dom/selector_checker.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_resolver.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/tree_scope.h"
#include "mitto/dom/user_agent_part.h"
#include "mitto/dom/web_font_fetches.h"
#include "mitto/dom/window.h"
#include "mitto/fonts/font_cache.h"
#include "mitto/fonts/font_copies.h"
#include "mitto/fonts/font_table.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/page_messages.h"
#include "mitto/style/color_resolution.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_to_length_conversion_data.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/font_size_style.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_font.h"
#include "mitto/style/style_initial_data.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Of every document of the process, whose versions start after one another, so
// that a style of one document is never taken for another's.
constinit uint64_t g_last_version = 0;

// FontCache::AcceptLanguagesChanged(): what Chrome's setting lists, or the
// browser's own language for none.
std::vector<std::string> AcceptLanguages(const PageStart& start) {
  std::vector<std::string> languages =
      base::SplitString(start.navigator.languages, ",", base::TRIM_WHITESPACE,
                        base::SPLIT_WANT_NONEMPTY);
  if (languages.empty()) {
    languages.push_back(start.locale);
  }
  return languages;
}

fonts::WindowsVersion WindowsVersionOf(const PageStart& start) {
  const std::string& version = start.navigator.user_agent_data.platform_version;
  // The standalone program has no Persona, and so none.
  return version.empty() ? fonts::WindowsVersion::k11
                         : fonts::WindowsVersionOf(version);
}

// The caller's copies of the Machine's font files, or null.
scoped_refptr<fonts::FontCopies>& PageFontCopies() {
  static base::NoDestructor<scoped_refptr<fonts::FontCopies>> copies;
  return *copies;
}

// The fonts of the Page's Machine, which all documents share. It lives as long
// as the process, so that a copy's face is asked for once.
fonts::FontCache& FontCacheOf(const PageStart& start) {
  static base::NoDestructor<fonts::FontCache> cache(
      fonts::FontTable::Of(WindowsVersionOf(start)), AcceptLanguages(start),
      PageFontCopies());
  return *cache;
}

// Whether a child has the same style below `a` as below `b`: they are equal,
// and so are those of the fields that equality leaves out, as Blink's does,
// which a child inherits or reads.
bool IsSameForChildren(const ComputedStyle& a, const ComputedStyle& b) {
  return a == b && a.IsEnsuredInDisplayNone() == b.IsEnsuredInDisplayNone() &&
         a.DarkColorScheme() == b.DarkColorScheme() &&
         a.ColorSchemeFlagsIsNormal() == b.ColorSchemeFlagsIsNormal() &&
         a.ColorSchemeForced() == b.ColorSchemeForced() &&
         a.IsInBlockifyingDisplay() == b.IsInBlockifyingDisplay() &&
         a.IsInInlinifyingDisplay() == b.IsInInlinifyingDisplay();
}

// Whether it is one of the four buttons that ::scroll-button() can be.
bool IsScrollButton(PseudoId pseudo_id) {
  switch (pseudo_id) {
    case kPseudoIdScrollButtonBlockStart:
    case kPseudoIdScrollButtonInlineStart:
    case kPseudoIdScrollButtonInlineEnd:
    case kPseudoIdScrollButtonBlockEnd:
      return true;
    default:
      return false;
  }
}

// The next body element in the root element, or null.
Element* NextBody(const Element& body) {
  Element* next = body.NextElementSibling();
  while (next && !next->HasHTMLTagName(u"body")) {
    next = next->NextElementSibling();
  }
  return next;
}

// Whether `element` scrolls, or is the root, and has a group of the markers in
// it. Its style must be up to date.
bool HasScrollMarkerGroup(const Element& element, uint64_t version) {
  const ComputedStyle& style = *element.ComputedStyleOf(version);
  return style.GetScrollMarkerGroup() &&
         (style.IsScrollContainer() ||
          &element == element.GetDocument().DocumentElement());
}

// StyleRecalcContext::has_scroller_ancestor_with_scroll_marker_group_property
// for what is in `element`'s parent.
bool IsInScrollMarkerGroup(const Element& element, uint64_t version) {
  for (const Element* ancestor = element.FlatTreeParentElement(); ancestor;
       ancestor = ancestor->FlatTreeParentElement()) {
    if (HasScrollMarkerGroup(*ancestor, version)) {
      return true;
    }
  }
  return false;
}

// Chrome knows nothing of a contrast theme where the feature is off.
SystemTheme SystemThemeOf(const PageStart& start,
                          const bindings::RuntimeFeatureSet& features) {
  const std::optional<SystemTheme> contrast_theme =
      features.IsEnabled(bindings::RuntimeFeature::kForcedColors)
          ? ContrastThemeNamed(start.contrast_theme)
          : std::nullopt;
  return contrast_theme.value_or(WindowsVersionOf(start) ==
                                         fonts::WindowsVersion::k10
                                     ? SystemTheme::kWindows10
                                     : SystemTheme::kWindows11);
}

// ViewTransitionUtils::ParentViewTransitionPseudoId(): the pseudo-element that
// this one of a view transition is in.
PseudoId ParentOfViewTransition(PseudoId pseudo_id) {
  switch (pseudo_id) {
    case kPseudoIdViewTransitionNew:
    case kPseudoIdViewTransitionOld:
      return kPseudoIdViewTransitionImagePair;
    case kPseudoIdViewTransitionImagePair:
    case kPseudoIdViewTransitionGroupChildren:
      return kPseudoIdViewTransitionGroup;
    case kPseudoIdViewTransitionGroup:
      return kPseudoIdViewTransition;
    default:
      return kPseudoIdNone;
  }
}

// RandomCacheKey::RandomNameForCaching().
std::u16string NameOf(const CssRandomKey& key) {
  if (key.ident().empty() || key.ua_ident().empty()) {
    return key.ident() + key.ua_ident();
  }
  return key.ident() + u" " + key.ua_ident();
}

// ComputedStyle::DependsOnFontMetrics(), without the parts that no style here
// has.
bool DependsOnFontMetrics(const ComputedStyle& style) {
  return style.HasGlyphRelativeUnits() ||
         style.CustomStyleCallbackDependsOnFont() ||
         style.GetFontDescription().size_adjust;
}

// The same of the element's last style or that of a pseudo-element of it, which
// is found again with the element's.
bool DependsOnFontMetrics(const Element& element) {
  if (DependsOnFontMetrics(*element.LastComputedStyle())) {
    return true;
  }
  const Element::PseudoElementStyles* const styles =
      element.GetPseudoElementStyles();
  return styles && std::ranges::any_of(*styles, [](const auto& entry) {
           return DependsOnFontMetrics(*entry.second);
         });
}

// The rules of an SVG file that a <use> names an element of, whose media are
// those of the page of its own that Blink gives it, which has no size.
MatchRequest RequestRulesOfSvgResource(ScopedStyleResolver& resolver,
                                       uint64_t rules_version) {
  MediaValues media;
  media.media_type = "screen";
  return resolver.Request(MediaQueryEvaluator(media, /*result_flags=*/nullptr),
                          rules_version);
}

ScopedStyleResolver& ScopedStyleResolverOf(Node& tree_root) {
  return tree_root.IsDocumentNode()
             ? static_cast<Document&>(tree_root).EnsureScopedStyleResolver()
             : static_cast<ShadowRoot&>(tree_root).EnsureScopedStyleResolver();
}

}  // namespace

StyleEngine::StyleEngine(Document& document,
                         const PageStart& start,
                         const MediaValues& media)
    : document_(&document),
      features_(bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
                    ->features()),
      font_cache_(FontCacheOf(start)),
      font_face_cache_(bindings::MakeGarbageCollected<FontFaceCache>()),
      web_font_fetches_(bindings::MakeGarbageCollected<WebFontFetches>()),
      font_selector_(base::MakeRefCounted<CssFontSelector>(*font_face_cache_)),
      viewport_size_(media.viewport_width, media.viewport_height),
      zoom_(media.device_pixel_ratio),
      system_theme_(SystemThemeOf(start, features_)),
      media_values_(media),
      evaluator_(media_values_, &media_query_result_flags_) {
  if (const FontFaceSet* const fonts = document.FontsIfAny()) {
    fonts->AddFontFacesTo(*font_face_cache_);
  }
}

StyleEngine::~StyleEngine() = default;

// static
void StyleEngine::SetFontCopies(scoped_refptr<fonts::FontCopies> copies) {
  PageFontCopies() = std::move(copies);
}

void StyleEngine::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(font_face_cache_);
  visitor->Trace(web_font_fetches_);
  animation_updates_.Trace(visitor);
  missed_animation_updates_.Trace(visitor);
  visitor->Trace(user_agent_part_);
}

const ComputedStyle* StyleEngine::EnsureComputedStyle(Element& element) {
  UpdateVersion();
  if (const ComputedStyle* const style = element.ComputedStyleOf(version_)) {
    return style;
  }
  if (!media_values_.strict_mode) {
    UpdateStylesUpToLastBody();
  }
  return UpdateStyleWithAncestors(element);
}

const ComputedStyle* StyleEngine::UpdateStyleWithAncestors(Element& element) {
  // The element and those around it, whose styles come before its own. The
  // document keeps them.
  std::vector<Element*> outdated;
  for (Element* ancestor = &element; !ancestor->ComputedStyleOf(version_);) {
    outdated.push_back(ancestor);
    Element* const parent = ancestor->FlatTreeParentElement();
    if (!parent) {
      if (ancestor != document_->DocumentElement()) {
        return nullptr;
      }
      break;
    }
    ancestor = parent;
  }
  for (Element* const ancestor : base::Reversed(outdated)) {
    UpdateStyle(*ancestor);
  }
  return element.ComputedStyleOf(version_);
}

const ComputedStyle* StyleEngine::EnsurePseudoElementStyle(
    Element& element,
    PseudoId pseudo_id,
    std::u16string_view argument) {
  DCHECK_NE(pseudo_id, kPseudoIdNone);
  // The placeholder, a file input's button and a select's picker are elements,
  // which a script may ask about before the control has boxes.
  const bool is_element = (pseudo_id == kPseudoIdPlaceholder ||
                           pseudo_id == kPseudoIdFileSelectorButton ||
                           pseudo_id == kPseudoIdPickerSelect) &&
                          element.IsConnected();
  if (is_element && element.HasHTMLTagName(u"input")) {
    static_cast<HTMLInputElement&>(element).EnsureShadowSubtree();
  } else if (is_element && element.HasHTMLTagName(u"select")) {
    element.UpdateUserAgentShadowTree();
  }
  if (!EnsureComputedStyle(element)) {
    return nullptr;
  }
  if (Element* const part =
          is_element ? element.GetStyledPseudoElement(pseudo_id) : nullptr) {
    return EnsureComputedStyle(*part);
  }
  switch (pseudo_id) {
    case kPseudoIdSearchText:
      if (!features_.IsEnabled(
              bindings::RuntimeFeature::kSearchTextHighlightPseudo)) {
        return nullptr;
      }
      break;
    case kPseudoIdScrollMarker:
      // A scroller has one itself if the marker has a box.
      if (!IsInScrollMarkerGroup(element, version_)) {
        if (!HasScrollMarkerGroup(element, version_)) {
          return nullptr;
        }
        const auto& styles = element.EnsurePseudoElementStyles();
        const auto cached = styles.find({pseudo_id, std::u16string(argument)});
        const ComputedStyle& marker =
            cached != styles.end()
                ? *cached->second
                : RecalcPseudoElementStyle(element, pseudo_id, argument,
                                           /*parent=*/nullptr);
        return marker.IsEnsuredInDisplayNone() ? nullptr : &marker;
      }
      break;
    case kPseudoIdScrollButton: {
      // Element::GetStyledPseudoElement(). A button that is generated has the
      // rules for its direction, and any other those for all four.
      const ComputedStyle& scroller = *element.ComputedStyleOf(version_);
      const PseudoId button = PseudoIdOfScrollButton(argument, &scroller);
      if (button != kPseudoIdScrollButton &&
          scroller.HasPseudoElementStyle(kPseudoIdScrollButton)) {
        const ComputedStyle* const style =
            EnsurePseudoElementStyle(element, button, /*argument=*/{});
        if (!style->IsEnsuredInDisplayNone()) {
          return style;
        }
      }
      break;
    }
    default:
      if (HasUserAgentPart(element, pseudo_id)) {
        return &EnsureUserAgentPartStyle(element, pseudo_id);
      }
      break;
  }

  const std::pair<PseudoId, std::u16string> key(pseudo_id, argument);
  const auto find = [&key](Element& of) -> const ComputedStyle* {
    const auto& styles = of.EnsurePseudoElementStyles();
    const auto it = styles.find(key);
    return it == styles.end() ? nullptr : it->second.get();
  };
  if (const ComputedStyle* const style = find(element)) {
    return style;
  }

  const ComputedStyle* parent = nullptr;
  if (IsHighlightPseudoElement(pseudo_id)) {
    // The highlights that it inherits from, from the outermost inwards.
    std::vector<Element*> outdated;
    for (Element* ancestor = ParentOfHighlight(element, pseudo_id, argument);
         ancestor;
         ancestor = ParentOfHighlight(*ancestor, pseudo_id, argument)) {
      parent = find(*ancestor);
      if (parent) {
        break;
      }
      outdated.push_back(ancestor);
    }
    for (Element* const ancestor : base::Reversed(outdated)) {
      parent =
          &RecalcPseudoElementStyle(*ancestor, pseudo_id, argument, parent);
    }
  } else if (const PseudoId around = ParentOfViewTransition(pseudo_id);
             around != kPseudoIdNone) {
    parent = EnsurePseudoElementStyle(
        element, around,
        around == kPseudoIdViewTransition ? std::u16string_view() : argument);
  }
  return &RecalcPseudoElementStyle(element, pseudo_id, argument, parent);
}

void StyleEngine::UpdateStyles(BoxTree* box_tree) {
  UpdateVersion();
  if (Element* const root = document_->DocumentElement()) {
    UpdateStylesFrom(*root, box_tree);
  }
}

void StyleEngine::UpdateStylesIn(Element& container, BoxTree& box_tree) {
  ClearStylesIn(container);
  UpdateStylesFrom(container, &box_tree);
}

void StyleEngine::UpdateStylesInHiddenContent(Element& hiding,
                                              BoxTree& box_tree) {
  UpdateStylesFrom(hiding, &box_tree);
}

void StyleEngine::UpdateStylesForOutOfFlow(
    Element& element,
    const PositioningContext& positioning,
    BoxTree& box_tree) {
  if (element.GetPseudoId() != kPseudoIdNone) {
    Element& originating =
        *layout_tree_builder_traversal::ParentElement(element);
    box_tree.DidUpdateStyleOfPseudoElement(
        static_cast<PseudoElement&>(element),
        RecalcPseudoElementStyle(originating, element.GetPseudoId(),
                                 /*argument=*/{}, /*parent=*/nullptr,
                                 &positioning));
    return;
  }
  ClearStylesIn(element);
  element.SetComputedStyle(RecalcStyle(element, &positioning), version_);
  UpdateStylesFrom(element, &box_tree);
}

void StyleEngine::ClearStylesIn(Element& container) {
  // An element without a style of this version has none in it that has one, as
  // those around an element get theirs first.
  std::vector<Element*> pending = {&container};
  while (!pending.empty()) {
    Element* const element = pending.back();
    pending.pop_back();
    for (Node* const child : FlatTreeChildren(*element)) {
      if (child->IsElementNode() &&
          static_cast<Element*>(child)->ComputedStyleOf(version_)) {
        pending.push_back(static_cast<Element*>(child));
      }
    }
    if (element != &container) {
      element->ClearComputedStyle();
    }
  }
  container.ClearPseudoElementStyles();
  // Those of earlier versions, which an element without a box can have in it,
  // go by the container too.
  uint64_t& outdated_from = container.GetStyleMarks().descendants_outdated_from;
  outdated_from = std::max(outdated_from, version_);
}

void StyleEngine::UpdateStylesFrom(Element& root,
                                   BoxTree* box_tree,
                                   const Element* last) {
  std::vector<Element*> pending = {&root};
  while (!pending.empty()) {
    Element* const element = pending.back();
    pending.pop_back();
    const ComputedStyle* style = element->ComputedStyleOf(version_);
    if (!style) {
      style = &UpdateStyle(*element);
    }
    if (element == last) {
      return;
    }
    if (style->IsEnsuredInDisplayNone()) {
      if (box_tree) {
        box_tree->DidLoseStyle(*element);
      }
      continue;
    }
    std::vector<Node*> children = FlatTreeChildren(*element);
    if (box_tree) {
      box_tree->DidUpdateStyle(*element, *style, children);
    }
    for (Node* const child : base::Reversed(children)) {
      if (child->IsElementNode()) {
        pending.push_back(static_cast<Element*>(child));
      }
    }
  }
}

void StyleEngine::UpdateStylesUpToLastBody() {
  Element* last = document_->FirstBodyElement();
  for (Element* body = last; body; body = NextBody(*body)) {
    last = body;
  }
  if (last && !last->ComputedStyleOf(version_)) {
    UpdateStylesFrom(*document_->DocumentElement(), /*box_tree=*/nullptr, last);
  }
}

void StyleEngine::DidChangeEverything() {
  is_everything_outdated_ = true;
  DidPutStylesOutOfDate();
}

void StyleEngine::DidChangeTree() {
  has_changed_ = true;
  if (StyleAffectedByLayout()) {
    DidPutStylesOutOfDate();
  }
}

void StyleEngine::DidPutStylesOutOfDate() {
  if (!first_change_) {
    first_change_ = StyleChangeTask::Current();
  }
}

void StyleEngine::DidChange(Element& element, StyleReach reach) {
  switch (reach) {
    case StyleReach::kNone:
      return;
    case StyleReach::kElement:
      element.GetStyleMarks().is_outdated = true;
      element.GetStyleMarks().is_only_animated = false;
      has_changed_ = true;
      DidPutStylesOutOfDate();
      return;
    case StyleReach::kDescendants:
      element.GetStyleMarks().is_outdated = true;
      element.GetStyleMarks().is_only_animated = false;
      DidChangeContentOf(element);
      return;
    case StyleReach::kSiblings:
      if (Element* const parent = element.ParentOrShadowHostElement()) {
        DidChangeContentOf(*parent);
        return;
      }
      break;
    case StyleReach::kDocument:
      break;
  }
  DidChangeEverything();
}

void StyleEngine::DidAnimate(Element& element) {
  Element::StyleMarks& marks = element.GetStyleMarks();
  if (!marks.is_outdated) {
    marks.is_outdated = true;
    marks.is_only_animated = true;
  }
  has_changed_ = true;
}

void StyleEngine::DidReadStyle(uint64_t made_style_count) {
  const uint32_t task = AnimationClock::CurrentTask();
  if (made_style_count_ != made_style_count || first_read_version_ == 0 ||
      task_of_last_read_ != task) {
    first_read_version_ = version_;
  }
  task_of_last_read_ = task;
}

void StyleEngine::WillAnimateStyles(const Window& window) {
  if (task_of_last_read_ != AnimationClock::CurrentTask()) {
    first_read_version_ = 0;
  }
  // Nobody made the styles here that a frame has shown since the last update.
  const std::optional<StyleChangeTask> version_change =
      FirstStyleVersionChangeSince(style_version_of_update_);
  has_outdated_box_styles_ =
      (first_change_ && window.MayHaveHadFrameSince(*first_change_)) ||
      (version_change && window.MayHaveHadFrameSince(*version_change));
}

void StyleEngine::DidChangeContentOf(Element& element) {
  // The next version has this number or, where another document has taken it, a
  // higher one.
  element.GetStyleMarks().descendants_outdated_from = g_last_version + 1;
  has_changed_ = true;
  DidPutStylesOutOfDate();
}

void StyleEngine::AddFeaturesOf(const RuleSet& rules, bool with_structure) {
  if (!rules_with_features_.insert(rules.Id()).second) {
    return;
  }
  if (with_structure) {
    rule_features_.Add(rules.Features());
    may_have_container_rules_ |= rules.HasContainers();
  } else {
    rule_features_.AddWithoutStructure(rules.Features());
  }
}

DefaultStyleSheets& StyleEngine::GetDefaultStyleSheets() const {
  static base::NoDestructor<DefaultStyleSheets> sheets(features_);
  return *sheets;
}

const scoped_refptr<const RuleSet>& StyleEngine::DefaultRules(
    DefaultStyleSheet sheet) {
  const scoped_refptr<const RuleSet>& rules =
      GetDefaultStyleSheets().Rules(sheet);
  // They count children only where style_invalidation.cc renews every style.
  AddFeaturesOf(*rules, /*with_structure=*/false);
  return rules;
}

MatchRequest StyleEngine::RulesOf(Node& tree_root) {
  ScopedStyleResolver& resolver = ScopedStyleResolverOf(tree_root);
  const bool has_same_rules = resolver.IsCurrent(rules_version_);
  const MatchRequest request =
      tree_root.IsDocumentNode() &&
              static_cast<Document&>(tree_root).IsSvgResource()
          ? RequestRulesOfSvgResource(resolver, rules_version_)
          : resolver.Request(evaluator_, rules_version_);
  if (!has_same_rules) {
    for (const scoped_refptr<const RuleSet>& rules : request.rule_sets) {
      AddFeaturesOf(*rules, /*with_structure=*/true);
    }
    if (resolver.TakeHasNewPositionTryRules()) {
      has_new_position_try_rules_ = true;
    }
    // Blink drops the faces of a shadow tree's rules too, and those of an SVG
    // file that a <use> names an element of stay with that file.
    if (&tree_root == document_.Get()) {
      UpdateFontFaces(request);
    }
  }
  return request;
}

bool StyleEngine::TakeHasNewPositionTryRules() {
  return std::exchange(has_new_position_try_rules_, false);
}

fonts::FontSelector* StyleEngine::GetFontSelector() const {
  return font_selector_.get();
}

bool StyleEngine::MayLoadFonts() const {
  return font_face_cache_->MayLoadFonts();
}

bool StyleEngine::MayLoadFontsOf(const ComputedStyle& style) const {
  return font_face_cache_->MayLoadFontsOf(
      style.GetFontDescription().ToFontDescription());
}

void StyleEngine::FontsNeedUpdate(fonts::FontInvalidationReason reason) {
  InvalidateFonts(reason);
  RunStyleChangeCallbacks();
}

void StyleEngine::InvalidateFonts(fonts::FontInvalidationReason reason) {
  font_selector_->FontFaceInvalidated(reason);
  fonts_need_update_ = true;
  has_changed_ = true;
  DidPutStylesOutOfDate();
  // At once, as the next styles may bring fonts that nothing was laid out with.
  if (BoxTree* const box_tree = document_->GetBoxTree()) {
    box_tree->FontsDidChange(reason);
  }
}

void StyleEngine::UpdateFontFaces(const MatchRequest& request) {
  std::vector<uint64_t> rule_sets;
  std::vector<scoped_refptr<const StyleRuleFontFace>> rules;
  std::vector<uint16_t> layer_orders;
  for (const scoped_refptr<const RuleSet>& rule_set : request.rule_sets) {
    rule_sets.push_back(rule_set->Id());
    for (const auto& rule : rule_set->FontFaceRules()) {
      rules.push_back(rule.rule);
      layer_orders.push_back(request.layers->LayerOrder(rule.layer));
    }
  }
  // ApplyRuleSetChanges(): sheets after all others leave the faces of those,
  // and any other change of the rules or of their layers makes every face anew.
  const bool is_appended =
      font_face_rule_sets_.size() <= rule_sets.size() &&
      std::ranges::equal(
          font_face_rule_sets_,
          base::span(rule_sets).first(font_face_rule_sets_.size()));
  bool has_changed = rules != font_face_rules_;
  for (size_t i = 0; i < rules.size() && !has_changed && !is_appended; ++i) {
    const FontFace* const font_face = font_face_cache_->FaceOf(*rules[i]);
    has_changed = font_face && font_face->LayerOrder() != layer_orders[i];
  }
  if (has_changed && !is_appended) {
    font_face_cache_->ClearCssConnected();
  }
  for (size_t i = 0; i < rules.size(); ++i) {
    if (FontFace* const font_face = font_face_cache_->FaceOf(*rules[i])) {
      font_face->SetLayerOrder(layer_orders[i]);
    } else if (has_changed) {
      if (FontFace* const new_face =
              FontFace::Create(*document_, rules[i], layer_orders[i])) {
        font_face_cache_->Add(*rules[i], *new_face);
      }
    }
  }
  font_face_rule_sets_ = std::move(rule_sets);
  font_face_rules_ = std::move(rules);
  if (has_changed) {
    web_font_fetches_->ForgetUnused();
    InvalidateFonts(fonts::FontInvalidationReason::kGeneralInvalidation);
  }
}

StyleResolverState::ElementContext::FunctionMatch StyleEngine::FindFunction(
    std::u16string_view name,
    const Node* tree_root) {
  while (tree_root) {
    // It is asked for rules again, as no element in it may have been, where it
    // is the tree around that of a ::part() rule's element.
    Node& root = const_cast<Node&>(*tree_root);
    RulesOf(root);
    if (const StyleRuleFunction* const function =
            ScopedStyleResolverOf(root).FindFunction(name)) {
      return {.function = function, .tree = tree_root};
    }
    const Element* const host = tree_root->OwnerShadowHost();
    tree_root = host ? &host->TreeRoot() : nullptr;
  }
  return {};
}

double StyleEngine::SizeOfInitialFont(CssUnit unit) {
  // The rules that the update of the initial style goes by may ask.
  UpdateInitialStyles();
  const FontSizeStyle style = initial_element_style_->GetFontSizeStyle();
  const CssToLengthConversionData::FontSizes sizes{style, style};
  CssToLengthConversionData::Flags flags = 0;
  return CssToLengthConversionData(WritingMode::kHorizontalTb, sizes,
                                   /*line_heights=*/sizes, viewport_size_,
                                   /*zoom=*/1, flags, /*element=*/nullptr)
      .ComputedPixels(1, unit);
}

StyleTreeId StyleEngine::TreeIdOf(const Node& tree_root) const {
  return tree_root.IsDocumentNode() || tree_root.IsShadowRoot()
             ? ScopedStyleResolverOf(const_cast<Node&>(tree_root)).TreeId()
             : StyleTreeId();
}

const Node* StyleEngine::FindTreeRoot(StyleTreeId tree,
                                      const Element& element) const {
  if (tree.is_null()) {
    return nullptr;
  }
  const Element* last = nullptr;
  for (const Element* ancestor = &element; ancestor;
       ancestor = layout_tree_builder_traversal::ParentElement(*ancestor)) {
    // The element of a pseudo-element comes next, with the same trees.
    if (ancestor->GetPseudoId() != kPseudoIdNone) {
      continue;
    }
    // The parent of the last one in its tree has the same root, which takes a
    // walk of its own to find.
    if (!last || last->ParentNode() != ancestor) {
      const Node& root = ancestor->TreeRoot();
      if (TreeIdOf(root) == tree) {
        return &root;
      }
    }
    const ShadowRoot* const shadow_root = ancestor->GetShadowRoot();
    if (shadow_root && TreeIdOf(*shadow_root) == tree) {
      return shadow_root;
    }
    last = ancestor;
  }
  return nullptr;
}

const StyleRulePositionTry* StyleEngine::FindPositionTryRule(
    const ScopedCssName& name,
    const Element& element) {
  const Node* tree_root = FindTreeRoot(name.tree, element);
  if (!tree_root) {
    tree_root = document_;
  }
  while (tree_root) {
    Node& root = const_cast<Node&>(*tree_root);
    RulesOf(root);
    if (const StyleRulePositionTry* const rule =
            ScopedStyleResolverOf(root).FindPositionTryRule(name.name)) {
      return rule;
    }
    const Element* const host = tree_root->OwnerShadowHost();
    tree_root = host ? &host->TreeRoot() : nullptr;
  }
  return nullptr;
}

scoped_refptr<const CounterStyleMap> StyleEngine::CounterStylesFor(
    StyleTreeId tree,
    const Element& element) {
  const Node* const tree_root = FindTreeRoot(tree, element);
  return tree_root ? CounterStylesOf(*tree_root)
                   : GetDefaultStyleSheets().CounterStyles();
}

scoped_refptr<const CounterStyleMap> StyleEngine::CounterStylesOf(
    const Node& tree_root) {
  const Element* const host = tree_root.OwnerShadowHost();
  scoped_refptr<const CounterStyleMap> outer =
      host ? CounterStylesOf(host->TreeRoot())
           : GetDefaultStyleSheets().CounterStyles();
  Node& root = const_cast<Node&>(tree_root);
  RulesOf(root);
  return ScopedStyleResolverOf(root).CounterStyles(std::move(outer));
}

StyleEngine::KeyframesMatch StyleEngine::FindKeyframesRule(
    const Element& element,
    std::u16string_view name,
    const Node* name_tree) {
  const auto find_in = [&](Node& root) {
    RulesOf(root);
    const ScopedStyleResolver& resolver = ScopedStyleResolverOf(root);
    const StyleRuleKeyframes* const rule = resolver.FindKeyframesRule(name);
    return rule ? KeyframesMatch{base::WrapRefCounted(rule), resolver.TreeId()}
                : KeyframesMatch();
  };
  Node* const tree = const_cast<Node*>(name_tree);
  // The trees around that one don't count, in contrast to the standard.
  if (tree && !RulesOf(*tree).rule_sets.empty()) {
    return find_in(*tree);
  }
  // CollectScopedResolversForHostedShadowTrees()
  if (ShadowRoot* const shadow_root = element.GetShadowRoot()) {
    if (KeyframesMatch match = find_in(*shadow_root); match.rule) {
      return match;
    }
  }
  // Those of the tree that the element is of, if it is a copy of one in the
  // shadow tree of a <use> (ScopedResolverFor()). The user agent's own are for
  // view transitions alone.
  return find_in(OriginatingTreeScopeOf(element));
}

PhysicalSize StyleEngine::InitialContainingBlockSize() const {
  // LocalFrameView has whole pixels of the display.
  return PhysicalSize(
      LayoutUnit(base::ClampRound(media_values_.viewport_width * zoom_)),
      LayoutUnit(base::ClampRound(media_values_.viewport_height * zoom_)));
}

bool StyleEngine::PrefersDark() const {
  return media_values_.preferred_color_scheme == MediaColorScheme::kDark;
}

void StyleEngine::SetPrefersDark(bool prefers_dark) {
  if (prefers_dark == PrefersDark()) {
    return;
  }
  media_values_.preferred_color_scheme =
      prefers_dark ? MediaColorScheme::kDark : MediaColorScheme::kLight;
  CollectRulesAgain();
  DidChangeEverything();
  RunStyleChangeCallbacks();
}

void StyleEngine::SetInitialZoom(float zoom) {
  zoom_ = zoom;
  media_values_.device_pixel_ratio = zoom;
  initial_style_ = nullptr;
  initial_style_inputs_.reset();
  CollectRulesAgain();
  DidChangeEverything();
  RunStyleChangeCallbacks();
}

void StyleEngine::SetViewportSize(const gfx::SizeF& size) {
  media_values_.viewport_width = size.width();
  media_values_.viewport_height = size.height();
  viewport_size_ =
      CssToLengthConversionData::ViewportSize(size.width(), size.height());
  CollectRulesAgain();
  is_viewport_outdated_ = true;
  DidPutStylesOutOfDate();
  RunStyleChangeCallbacks();
}

bool StyleEngine::MayHaveViewportDependentMediaQueries() {
  UpdateVersion();
  return media_query_result_flags_.is_viewport_dependent;
}

bool StyleEngine::HasViewportDependentPropertyRegistrations() {
  UpdateVersion();
  UpdateInitialData();
  return initial_data_goes_by_viewport_;
}

double StyleEngine::RandomBaseValue(const CssRandomKey& key,
                                    Element& element,
                                    PseudoId part) {
  RandomBaseValues& values = key.IsElementScoped()
                                 ? element.EnsureRandomBaseValues()
                                 : random_base_values_;
  std::u16string name = NameOf(key);
  if (key.IsElementScoped() && part != kPseudoIdNone) {
    // No name of an author holds this character.
    name += u'\0';
    name += base::NumberToString16(part);
  }
  const auto [value, is_new] = values.try_emplace(std::move(name), 0);
  if (is_new) {
    value->second = base::RandDouble();
  }
  return value->second;
}

void StyleEngine::CollectRulesAgain() {
  rule_features_ = RuleFeatures();
  rules_with_features_.clear();
  ++rules_version_;
}

uint64_t StyleEngine::UpdateVersion() {
  is_everything_outdated_ |= std::exchange(is_viewport_outdated_, false);
  if (const uint64_t style_version = StyleVersion();
      style_version_ != style_version) {
    style_version_ = style_version;
    is_everything_outdated_ = true;
    CollectRulesAgain();
  }
  if (!has_changed_ && !is_everything_outdated_) {
    return version_;
  }
  version_ = ++g_last_version;
  has_changed_ = false;
  if (std::exchange(fonts_need_update_, false)) {
    fonts_valid_from_ = version_;
  }
  if (!is_everything_outdated_) {
    return version_;
  }
  is_everything_outdated_ = false;
  valid_from_ = version_;

  const bool strict_mode = !document_->InQuirksMode();
  if (media_values_.strict_mode != strict_mode) {
    media_values_.strict_mode = strict_mode;
    ++rules_version_;
  }
  page_color_schemes_ = FindPageColorSchemes();
  UpdateDeclaredProperties();
  UpdateInitialData();
  UpdateInitialStyles();
  // The faces of its rules are there before any style of this version, which
  // they make no difference to later.
  RulesOf(*document_);
  fonts_need_update_ = false;
  has_changed_ = false;
  return version_;
}

ColorSchemeFlags StyleEngine::FindPageColorSchemes() const {
  if (!document_->MayHaveColorSchemeMeta()) {
    return ColorSchemeFlags::kNormal;
  }
  const scoped_refptr<const CssParserContext> context =
      document_->MakeCssParserContext(CssParserMode::kHtmlStandardMode);
  for (Node* node = document_->DocumentElement(); node;
       node = node->NextInTree(document_.Get())) {
    if (!node->IsElementNode()) {
      continue;
    }
    const auto& element = static_cast<const Element&>(*node);
    const std::u16string* const name = element.HasHTMLTagName(u"meta")
                                           ? element.FindAttribute(u"name")
                                           : nullptr;
    const std::u16string* const content = element.FindAttribute(u"content");
    if (!name || !content ||
        !base::EqualsCaseInsensitiveASCII(*name, u"color-scheme")) {
      continue;
    }
    CssTokenStream stream(StripHTMLSpaces(*content));
    const scoped_refptr<const CssValue> value =
        CssPropertyParser::ParseSingleValue(CssPropertyId::kColorScheme, stream,
                                            *context);
    if (!value) {
      continue;
    }
    const auto* const schemes = DynamicTo<CssValueList>(value.get());
    std::vector<std::u16string> names;
    return schemes
               ? style_builder_converter::ExtractColorSchemes(*schemes, names)
               : ColorSchemeFlags::kNormal;
  }
  return ColorSchemeFlags::kNormal;
}

void StyleEngine::UpdateDeclaredProperties() {
  if (property_rules_version_ == rules_version_) {
    return;
  }
  property_rules_version_ = rules_version_;
  // Not those of shadow trees, which register nothing in Chrome.
  const MatchRequest request = RulesOf(*document_);
  std::vector<PropertyRule> rules;
  for (const scoped_refptr<const RuleSet>& rule_set : request.rule_sets) {
    for (const auto& [rule, layer] : rule_set->PropertyRules()) {
      rules.push_back({rule, request.layers->LayerOrder(layer)});
    }
  }
  if (rules == property_rules_) {
    return;
  }
  property_rules_ = std::move(rules);

  // AddPropertyRulesFromSheets(): the last valid rule in the highest layer
  // counts.
  PropertyRegistry& registry = document_->EnsurePropertyRegistry();
  registry.RemoveDeclaredProperties();
  const scoped_refptr<const CssParserContext> context =
      document_->ElementSheetParserContext();
  // Their sheets named the images of the initial values.
  const CssImageNames::Pause pause(*document_->StyleImageNames());
  std::map<std::u16string_view, uint16_t> layer_orders;
  for (const auto& [rule, layer_order] : property_rules_) {
    scoped_refptr<const PropertyRegistration> registration =
        PropertyRegistration::ForDeclaredProperty(rule, *context);
    if (!registration) {
      continue;
    }
    const auto [found, is_new] =
        layer_orders.try_emplace(rule->Name(), layer_order);
    if (!is_new && layer_order < found->second) {
      continue;
    }
    found->second = layer_order;
    registry.DeclareProperty(rule->Name(), std::move(registration));
  }
}

void StyleEngine::UpdateInitialData() {
  const PropertyRegistry* const registry = document_->GetPropertyRegistry();
  if (!registry || (initial_data_version_ == registry->Version() &&
                    !(initial_data_goes_by_viewport_ &&
                      initial_data_viewport_size_ != viewport_size_))) {
    return;
  }
  initial_data_version_ = registry->Version();
  initial_data_goes_by_viewport_ = false;
  if (registry->IsEmpty()) {
    initial_data_ = nullptr;
    return;
  }
  // ConvertRegisteredPropertyInitialValue(). No initial value goes by a font,
  // except in light-dark() and contrast-color(), which Blink's check of it
  // takes whatever they hold.
  const CssToLengthConversionData::FontSizes no_fonts{FontSizeStyle(),
                                                      FontSizeStyle()};
  CssToLengthConversionData::Flags flags = 0;
  const CssToLengthConversionData length_resolver(
      WritingMode::kHorizontalTb, no_fonts, no_fonts, viewport_size_,
      /*zoom=*/1, flags, /*element=*/nullptr);
  initial_data_ = base::MakeRefCounted<StyleInitialData>(
      *registry,
      ColorContext{.length_resolver = length_resolver,
                   .text_link_colors = document_->GetTextLinkColors(),
                   .system_theme = system_theme_},
      *document_->ElementSheetParserContext());
  initial_data_goes_by_viewport_ =
      (flags & (CssToLengthConversionData::kViewport |
                CssToLengthConversionData::kSmallLargeViewport |
                CssToLengthConversionData::kDynamicViewport)) != 0;
  initial_data_viewport_size_ = viewport_size_;
}

void StyleEngine::UpdateInitialStyles() {
  InitialStyleInputs inputs{.initial_data = initial_data_,
                            .content_language = document_->ContentLanguage(),
                            .page_color_schemes = page_color_schemes_,
                            .design_mode = document_->InDesignMode(),
                            .prefers_dark = PrefersDark(),
                            .quirks_mode = document_->InQuirksMode()};
  if (initial_style_inputs_ == inputs) {
    return;
  }
  initial_style_inputs_ = std::move(inputs);

  // StyleResolver::CreateInitialStyle().
  if (!initial_style_) {
    ComputedStyleBuilder builder(ComputedStyle::Initial());
    SetZoomedInitialLineWidths(zoom_, builder);
    initial_style_ = builder.BuildStyle();
  }

  // StyleResolver::InitialStyleBuilderForElement(), without the order of text
  // in visual order, which a Page knows nothing of.
  ComputedStyleBuilder builder(*initial_style_);
  builder.SetZoom(zoom_);
  builder.SetEffectiveZoom(zoom_);
  builder.SetInForcedColorsMode(IsContrastTheme(system_theme_));
  builder.SetInitialData(initial_data_);
  // SetUsedColorScheme().
  builder.SetDarkColorScheme(
      HasAnyFlag(page_color_schemes_, ColorSchemeFlags::kDark) &&
      (PrefersDark() ||
       !HasAnyFlag(page_color_schemes_, ColorSchemeFlags::kLight)));
  builder.SetColorSchemeFlagsIsNormal(page_color_schemes_ ==
                                      ColorSchemeFlags::kNormal);
  StyleFontDescription description = builder.GetFontDescription();
  description.locale = initial_style_inputs_->content_language;
  builder.SetFont(base::MakeRefCounted<StyleFont>(
      std::move(description), GetFontCache(), GetFontSelector()));
  builder.SetUserModify(initial_style_inputs_->design_mode
                            ? EUserModify::kReadWrite
                            : EUserModify::kReadOnly);
  FontBuilder(builder, GetFontCache(), initial_style_inputs_->quirks_mode,
              GetFontSelector())
      .CreateInitialFont();
  initial_element_style_ = builder.BuildStyle();
}

StyleParents StyleEngine::FindStyleParents(Element& element,
                                           bool& is_in_display_none) {
  Element* const parent = element.FlatTreeParentElement();
  const ComputedStyle* parent_style =
      parent ? parent->ComputedStyleOf(version_) : initial_element_style_.get();
  const ComputedStyle* layout_parent_style =
      &StyleWithBox(parent, *parent_style);
  is_in_display_none = parent && parent_style->IsEnsuredInDisplayNone();
  if (const PseudoId part =
          parent ? UserAgentPartAround(*parent, element) : kPseudoIdNone;
      part != kPseudoIdNone) {
    parent_style = &EnsureUserAgentPartStyle(*parent, part);
    if (parent_style->Display() != EDisplay::kContents) {
      layout_parent_style = parent_style;
    }
    is_in_display_none |= parent_style->IsEnsuredInDisplayNone();
  }
  if (parent && IsInPlainUserAgentSlot(*parent, element)) {
    parent_style = &EnsureUserAgentSlotStyle(
        *parent, UserAgentPartAround(*parent, element));
  }
  Element* const root = document_->DocumentElement();
  return {.parent = *parent_style,
          .layout_parent = *layout_parent_style,
          .root = &element == root ? nullptr : root->ComputedStyleOf(version_)};
}

bool StyleEngine::IsOnlyOutdatedByMarks(Element& element,
                                        Element* parent) const {
  const uint64_t last_version = element.ComputedStyleVersion();
  if (!element.LastComputedStyle() || last_version < valid_from_) {
    return false;
  }
  if (last_version < fonts_valid_from_ && DependsOnFontMetrics(element)) {
    return false;
  }
  if (!parent) {
    return true;
  }
  const Element::StyleMarks& marks = parent->GetStyleMarks();
  return last_version >= marks.children_outdated_from &&
         last_version >= marks.descendants_outdated_from;
}

const ComputedStyle& StyleEngine::UpdateStyle(Element& element) {
  Element* const parent = element.FlatTreeParentElement();
  Element::StyleMarks& marks = element.GetStyleMarks();
  if (parent) {
    // What is in the parent is also in the element.
    const uint64_t outdated_from =
        parent->GetStyleMarks().descendants_outdated_from;
    if (element.ComputedStyleVersion() < outdated_from) {
      marks.descendants_outdated_from =
          std::max(marks.descendants_outdated_from, outdated_from);
    }
  }
  const bool has_own_change = marks.is_outdated && !marks.is_only_animated;
  if (!IsOnlyOutdatedByMarks(element, parent)) {
    marks.is_only_animated = false;
  } else if (!marks.is_outdated) {
    element.KeepComputedStyle(version_);
    return *element.LastComputedStyle();
  }

  // Only layout tries fallbacks, so the styles in a container that is at one
  // are out of date for anchored() in @container.
  OutOfFlowData* const out_of_flow_data = element.GetOutOfFlowData();
  const bool leaves_fallback =
      out_of_flow_data && out_of_flow_data->ClearAnchoredFallback();

  // Where every style is renewed, those of the children are anyway, and none
  // of theirs is newer than the element's.
  const scoped_refptr<const ComputedStyle> last =
      element.ComputedStyleVersion() >= valid_from_
          ? element.LastComputedStyle()
          : nullptr;
  element.SetComputedStyle(RecalcStyle(element), version_);
  marks.has_own_new_style |= has_own_change;
  ++made_style_count_;
  const ComputedStyle& style = *element.LastComputedStyle();
  element.DidRecalcStyle(style);
  // The children also go by the parts of the element that they are in, and
  // without a box of its own by the style of what it is in. Those in the user
  // agent's shadow tree go by the rules for the element, as `input.a` in
  // `input.a::placeholder`.
  const bool has_parts =
      element.GetShadowRoot() && element.GetShadowRoot()->IsUserAgent();
  if (last && !leaves_fallback && IsSameForChildren(*last, style) &&
      style.Display() != EDisplay::kContents &&
      !HasUserAgentPartAroundChildren(element) && !has_parts) {
    return style;
  }
  marks.children_outdated_from = version_;
  // Lengths in rem go by the root element's style, and parts in the user
  // agent's shadow tree, however deep, by the look of their control.
  if (asks_for_containers_ || &element == document_->DocumentElement() ||
      has_parts) {
    marks.descendants_outdated_from = version_;
  }
  return style;
}

scoped_refptr<const ComputedStyle> StyleEngine::RecalcStyle(
    Element& element,
    const PositioningContext* positioning) {
  if (scoped_refptr<const ComputedStyle> style =
          element.CustomStyleForLayoutObject(*this)) {
    return style;
  }
  bool is_in_display_none;
  const StyleParents parents = FindStyleParents(element, is_in_display_none);
  scoped_refptr<const ComputedStyle> style =
      ResolveStyle(element, /*part=*/nullptr, parents, is_in_display_none,
                   *this, positioning);
  if (style->GetPositionTryFallbacks() || style->HasAnchorFunctions()) {
    SetStyleAffectedByLayout();
  }
  KeepOldStyle(element, kPseudoIdNone);
  return style;
}

KleeneValue StyleEngine::EvaluateContainerStyleFeature(
    Element& container,
    PseudoId part,
    const MediaQueryExp& feature) {
  const std::tuple key(&container, part, &feature);
  const auto found = container_answers_.find(key);
  if (found != container_answers_.end()) {
    return found->second;
  }
  const bool is_outermost = !is_asking_container_;
  const base::AutoReset<bool> is_asking(&is_asking_container_, true);
  KleeneValue answer;
  if (part == kPseudoIdNone) {
    bool is_in_display_none;
    answer = mitto::EvaluateContainerStyleFeature(
        container, /*part=*/nullptr, *container.ComputedStyleOf(version_),
        FindStyleParents(container, is_in_display_none), feature, *this);
  } else {
    // As EnsureUserAgentPartStyle() resolves the part's style.
    const ComputedStyle& part_style = EnsureUserAgentPartStyle(container, part);
    const ComputedStyle& parent = *container.ComputedStyleOf(version_);
    const UserAgentPart user_agent_part{.host = container, .id = part};
    const StyleParents parents{
        .parent = parent,
        .layout_parent = StyleWithBox(&container, parent),
        .root = document_->DocumentElement()->ComputedStyleOf(version_)};
    answer = mitto::EvaluateContainerStyleFeature(*user_agent_part_,
                                                  &user_agent_part, part_style,
                                                  parents, feature, *this);
  }
  if (is_outermost) {
    container_answers_.clear();
  } else {
    container_answers_.emplace(key, answer);
  }
  return answer;
}

KleeneValue StyleEngine::EvaluateContainerSizeFeature(
    Element& container,
    const MediaQueryExp& feature,
    const ContainerSizeValues& size,
    CssToLengthConversionData::Flags& flags) {
  return mitto::EvaluateContainerSizeFeature(container, feature, size, flags,
                                             *this);
}

const ComputedStyle& StyleEngine::EnsureUserAgentPartStyle(Element& host,
                                                           PseudoId pseudo_id) {
  scoped_refptr<const ComputedStyle>& style =
      host.EnsurePseudoElementStyles()[{pseudo_id, std::u16string()}];
  if (!style) {
    if (!user_agent_part_) {
      user_agent_part_ = CreateUserAgentPart(*document_, pseudo_id);
    }
    const ComputedStyle& parent = *host.ComputedStyleOf(version_);
    const UserAgentPart part{.host = host, .id = pseudo_id};
    const StyleParents parents{
        .parent = parent,
        .layout_parent = StyleWithBox(&host, parent),
        .root = document_->DocumentElement()->ComputedStyleOf(version_)};
    style = ResolveStyle(*user_agent_part_, &part, parents,
                         parent.IsEnsuredInDisplayNone(), *this);
  }
  return *style;
}

const ComputedStyle& StyleEngine::EnsureUserAgentSlotStyle(Element& host,
                                                           PseudoId part) {
  using enum ComputedStyleBuilder::ShadowBoundary;
  const ComputedStyle& parent = part == kPseudoIdNone
                                    ? *host.ComputedStyleOf(version_)
                                    : EnsureUserAgentPartStyle(host, part);
  // No pseudo-element takes such an argument.
  scoped_refptr<const ComputedStyle>& style =
      host.EnsurePseudoElementStyles()[{part, u"slot"}];
  if (!style) {
    style = ResolveUserAgentSlotStyle(
        parent, part == kPseudoIdNone ? kCrossed : kNone, *this);
  }
  return *style;
}

bool StyleEngine::BeginAnimationUpdate() {
  if (is_in_animation_update_) {
    return false;
  }
  is_in_animation_update_ = true;
  // Nothing else may hold one of them.
  for (size_t i = 0; i < missed_animation_updates_.size(); ++i) {
    if (Element* const element = missed_animation_updates_[i]) {
      DidChange(*element, StyleReach::kElement);
    }
  }
  missed_animation_updates_.clear();
  return true;
}

void StyleEngine::ApplyAnimationUpdates() {
  if (animation_updates_.empty()) {
    return;
  }
  const ScriptForbiddenScope forbid_script;
  // `animation_updates_` keeps them alive until the end. In Blink an animation
  // whose box goes ends as it does, before all others change. The style of its
  // element, which may be read without a box, has yet to lose what it did.
  const std::vector<CssAnimations*> updates = animation_updates_.ToStdVector();
  for (CssAnimations* const animations : updates) {
    if (animations->IsCancelledInUpdate()) {
      animations->Cancel();
    }
  }
  {
    const base::AutoReset<bool> is_applying(&is_applying_animations_, true);
    for (CssAnimations* const animations : updates) {
      animations->ApplyPendingUpdate();
    }
  }
  animation_updates_.clear();
}

void StyleEngine::EndAnimationUpdate() {
  DCHECK(animation_updates_.empty()) << "Missing Apply()";
  is_in_animation_update_ = false;
  first_read_version_ = 0;
  style_version_of_update_ = style_version_;
  first_change_.reset();
  has_outdated_box_styles_ = false;
  old_styles_.clear();
}

void StyleEngine::AddAnimationUpdate(CssAnimations& animations) {
  DCHECK(is_in_animation_update_);
  DCHECK(!is_applying_animations_);
  if (animations.WaitToApply()) {
    animation_updates_.push_back(&animations);
  }
}

void StyleEngine::DidMissAnimationUpdate(Element& element) {
  DCHECK(!is_in_animation_update_);
  missed_animation_updates_.push_back(&element);
}

void StyleEngine::CancelCssAnimations(Element& element, PseudoId pseudo_id) {
  ElementAnimations* const of_element = element.GetElementAnimations();
  CssAnimations* const animations =
      of_element ? of_element->GetCssAnimations(pseudo_id) : nullptr;
  if (!animations) {
    return;
  }
  animations->SetStyleWithoutBox(nullptr);
  if (animations->IsEmpty()) {
    return;
  }
  if (is_in_animation_update_) {
    animations->CancelInUpdate();
    AddAnimationUpdate(*animations);
  } else {
    animations->Cancel();
  }
}

void StyleEngine::CancelCssAnimationsOf(Element& element,
                                        bool pseudo_elements_only) {
  if (!element.GetElementAnimations()) {
    return;
  }
  if (!pseudo_elements_only) {
    CancelCssAnimations(element, kPseudoIdNone);
  }
  for (const PseudoId pseudo_id : CssAnimations::kPseudoIds) {
    CancelCssAnimations(element, pseudo_id);
  }
}

void StyleEngine::CancelCssAnimationsInHiddenContent(Element& element) {
  std::vector<const Element*> pending = {&element};
  while (!pending.empty()) {
    const Element* const parent = pending.back();
    pending.pop_back();
    for (Node* const node : FlatTreeChildren(*parent)) {
      if (!node->IsElementNode()) {
        continue;
      }
      auto& child = static_cast<Element&>(*node);
      if (!child.BoxStyle()) {
        CancelCssAnimationsOf(child, /*pseudo_elements_only=*/false);
        child.ClearPseudoElements();
        pending.push_back(&child);
      }
    }
  }
}

scoped_refptr<const ComputedStyle> StyleEngine::StyleForInterpolations(
    Element& element,
    PseudoId pseudo_id,
    const ActiveInterpolations& interpolations) {
  return mitto::StyleForInterpolations(element, pseudo_id,
                                       FindAnimationParents(element, pseudo_id),
                                       interpolations, *this);
}

scoped_refptr<const CssValue> StyleEngine::ComputeValue(
    Element& element,
    PseudoId pseudo_id,
    const ComputedStyle& base_style,
    const CssPropertyValue& property) {
  return mitto::ComputeValue(element, pseudo_id,
                             FindAnimationParents(element, pseudo_id),
                             base_style, property, *this);
}

InterpolationWay StyleEngine::FindInterpolationWay(
    Element& element,
    PseudoId pseudo_id,
    const CssPropertyName& property,
    const KeyframeValue& start,
    const KeyframeValue& end) {
  return mitto::FindInterpolationWay(element, pseudo_id,
                                     FindAnimationParents(element, pseudo_id),
                                     property, start, end, *this);
}

scoped_refptr<const ComputedStyle> StyleEngine::StyleWithTransitions(
    Element& element,
    PseudoId pseudo_id,
    const ComputedStyle& base_style,
    const ActiveInterpolations& interpolations) {
  return mitto::StyleWithTransitions(element, pseudo_id,
                                     FindAnimationParents(element, pseudo_id),
                                     base_style, interpolations, *this);
}

scoped_refptr<const ComputedStyle> StyleEngine::StyleWithoutAnimationsAround(
    Element& element,
    PseudoId pseudo_id,
    Element& root,
    bool with_starting_style,
    const PositioningContext* positioning) {
  // From the element outwards, or from what is around it.
  std::vector<Element*> around;
  for (Element* ancestor = pseudo_id == kPseudoIdNone
                               ? element.FlatTreeParentElement()
                               : &element;
       ; ancestor = ancestor->FlatTreeParentElement()) {
    around.push_back(ancestor);
    if (ancestor == &root) {
      break;
    }
  }

  scoped_refptr<const ComputedStyle> parent;
  scoped_refptr<const ComputedStyle> layout_parent;
  const auto resolve = [&](Element& styled, PseudoId styled_pseudo_id,
                           ElementRuleCollector::StartingStyle starting_style,
                           const PositioningContext* styled_positioning) {
    // One in a part of the user agent's goes by that, whose style has what is
    // animated around it.
    Element* const flat_parent = styled_pseudo_id == kPseudoIdNone
                                     ? styled.FlatTreeParentElement()
                                     : nullptr;
    const bool is_in_part =
        flat_parent &&
        (UserAgentPartAround(*flat_parent, styled) != kPseudoIdNone ||
         IsInPlainUserAgentSlot(*flat_parent, styled));
    if (!parent || is_in_part) {
      return ResolveBaseStyle(styled, styled_pseudo_id,
                              FindAnimationParents(styled, styled_pseudo_id),
                              starting_style, *this, styled_positioning);
    }
    return ResolveBaseStyle(
        styled, styled_pseudo_id,
        {.parent = *parent,
         .layout_parent = *layout_parent,
         .root = document_->DocumentElement()->ComputedStyleOf(version_)},
        starting_style, *this, styled_positioning);
  };
  for (Element* const ancestor : base::Reversed(around)) {
    if (!parent) {
      layout_parent = base::WrapRefCounted(
          &FindAnimationParents(*ancestor, kPseudoIdNone).layout_parent);
    }
    // @starting-style never counts for these.
    parent = resolve(*ancestor, kPseudoIdNone,
                     ElementRuleCollector::StartingStyle::kIgnored,
                     /*styled_positioning=*/nullptr);
    if (parent->Display() != EDisplay::kContents) {
      layout_parent = parent;
    }
  }
  return resolve(element, pseudo_id,
                 with_starting_style
                     ? ElementRuleCollector::StartingStyle::kApplied
                     : ElementRuleCollector::StartingStyle::kIgnored,
                 positioning);
}

const std::vector<CssPropertyId>& StyleEngine::PropertiesForTransitionAll(
    bool with_discrete) {
  std::vector<CssPropertyId>& properties =
      properties_for_transition_all_[with_discrete];
  if (!properties.empty()) {
    return properties;
  }
  for (int i = kFirstCssPropertyId; i <= kLastCssPropertyId; ++i) {
    const CssPropertyId id = static_cast<CssPropertyId>(i);
    switch (id) {
      case CssPropertyId::kAll:
      // No other transition is to overlap those of perspective-origin and
      // transform-origin.
      case CssPropertyId::kWebkitPerspectiveOriginX:
      case CssPropertyId::kWebkitPerspectiveOriginY:
      case CssPropertyId::kWebkitTransformOriginX:
      case CssPropertyId::kWebkitTransformOriginY:
      case CssPropertyId::kWebkitTransformOriginZ:
        continue;
      default:
        break;
    }
    const CssProperty& property = CssProperty::Get(id);
    if (property.IsProperty() && !property.IsShorthand() &&
        !property.IsAnimationAffecting() &&
        (with_discrete || property.Has(CssProperty::kInterpolable)) &&
        property.IsWebExposed(features_)) {
      properties.push_back(id);
    }
  }
  return properties;
}

bool StyleEngine::IsInherited(const CssPropertyName& property) const {
  if (!property.IsCustomProperty()) {
    return CssProperty::Get(property.id()).IsInherited();
  }
  const PropertyRegistry* const registry = document_->GetPropertyRegistry();
  const PropertyRegistration* const registration =
      registry ? registry->Registration(property.custom_property_name())
               : nullptr;
  return !registration || registration->Inherits();
}

scoped_refptr<const ComputedStyle> StyleEngine::OldStyleOf(Element& element,
                                                           PseudoId pseudo_id) {
  DCHECK(is_in_animation_update_);
  const std::pair<const Element*, PseudoId> key(&element, pseudo_id);
  if (const auto it = old_styles_.find(key); it != old_styles_.end()) {
    return it->second;
  }
  const Element* const styled = pseudo_id == kPseudoIdNone
                                    ? &element
                                    : element.GetPseudoElement(pseudo_id);
  const ComputedStyle* style =
      styled && !has_outdated_box_styles_ ? styled->BoxStyle() : nullptr;
  if (pseudo_id == kPseudoIdNone && first_read_version_ != 0 &&
      element.ComputedStyleVersion() >= first_read_version_) {
    // No box was made for it.
    style = element.LastComputedStyle().get();
    if (style && (element.GetStyleMarks().has_left_tree ||
                  style->IsEnsuredInDisplayNone() ||
                  style->Display() == EDisplay::kNone)) {
      style = nullptr;
    }
  } else if (!style) {
    const ElementAnimations* const of_element = element.GetElementAnimations();
    const CssAnimations* const animations =
        of_element ? of_element->GetCssAnimations(pseudo_id) : nullptr;
    style = animations ? animations->StyleWithoutBox() : nullptr;
  }
  const scoped_refptr<const ComputedStyle> old_style(style);
  if (StyleAffectedByLayout()) {
    old_styles_.emplace(key, old_style);
  }
  return old_style;
}

void StyleEngine::KeepOldStyle(Element& element, PseudoId pseudo_id) {
  if (is_in_animation_update_ && StyleAffectedByLayout() &&
      document_->MayAnimateStyles() && CssAnimations::Supports(pseudo_id)) {
    OldStyleOf(element, pseudo_id);
  }
}

StyleParents StyleEngine::FindAnimationParents(Element& element,
                                               PseudoId pseudo_id) {
  if (pseudo_id == kPseudoIdNone) {
    bool is_in_display_none;
    return FindStyleParents(element, is_in_display_none);
  }
  return {.parent = *element.ComputedStyleOf(version_),
          .layout_parent = LayoutParentOfPseudoElement(element, pseudo_id),
          .root = document_->DocumentElement()->ComputedStyleOf(version_)};
}

const ComputedStyle& StyleEngine::StyleWithBox(const Element* ancestor,
                                               const ComputedStyle& style) {
  // LayoutTreeBuilderTraversal::LayoutParentElement().
  const ComputedStyle* result = &style;
  while (ancestor && result->Display() == EDisplay::kContents) {
    Element* const parent = ancestor->FlatTreeParentElement();
    if (!parent) {
      break;
    }
    const PseudoId part = UserAgentPartAround(*parent, *ancestor);
    if (part != kPseudoIdNone) {
      result = &EnsureUserAgentPartStyle(*parent, part);
    }
    if (part == kPseudoIdNone || result->Display() == EDisplay::kContents) {
      result = parent->ComputedStyleOf(version_);
    }
    ancestor = parent;
  }
  return *result;
}

const ComputedStyle& StyleEngine::LayoutParentOfPseudoElement(
    const Element& element,
    PseudoId pseudo_id) {
  const ComputedStyle& style = *element.ComputedStyleOf(version_);
  // ParentLayoutObject() gives none in `display: none`.
  if (style.IsEnsuredInDisplayNone()) {
    return style;
  }
  if (!IsScrollButton(pseudo_id) || &element == document_->DocumentElement()) {
    return StyleWithBox(&element, style);
  }
  // PseudoElement::IsLayoutSiblingOfOriginatingElement(): the button is beside
  // the nearest that has a box, of the element and what is around it.
  bool has_sibling = style.Display() != EDisplay::kContents;
  const Element* child = &element;
  while (Element* const parent = child->FlatTreeParentElement()) {
    const PseudoId part = UserAgentPartAround(*parent, *child);
    for (const ComputedStyle* const around :
         {part != kPseudoIdNone ? &EnsureUserAgentPartStyle(*parent, part)
                                : nullptr,
          parent->ComputedStyleOf(version_)}) {
      if (!around || around->Display() == EDisplay::kContents) {
        continue;
      }
      if (has_sibling) {
        return *around;
      }
      has_sibling = true;
    }
    child = parent;
  }
  return style;
}

Element* StyleEngine::ParentOfHighlight(const Element& element,
                                        PseudoId pseudo_id,
                                        std::u16string_view argument) {
  for (Element* ancestor = element.FlatTreeParentElement(); ancestor;
       ancestor = ancestor->FlatTreeParentElement()) {
    if (ancestor->ComputedStyleOf(version_)->HasPseudoElementStyle(pseudo_id) &&
        (pseudo_id != kPseudoIdHighlight ||
         HasRulesForPseudoElement(*ancestor, pseudo_id, argument, *this))) {
      return ancestor;
    }
  }
  return nullptr;
}

const ComputedStyle& StyleEngine::RecalcPseudoElementStyle(
    Element& element,
    PseudoId pseudo_id,
    std::u16string_view argument,
    const ComputedStyle* parent,
    const PositioningContext* positioning) {
  const ComputedStyle& style = *element.ComputedStyleOf(version_);
  const ComputedStyle& root =
      *document_->DocumentElement()->ComputedStyleOf(version_);
  scoped_refptr<const ComputedStyle> result;
  if (IsHighlightPseudoElement(pseudo_id)) {
    const ComputedStyle& inherited = parent ? *parent : *initial_element_style_;
    result = ResolvePseudoElementStyle(element, pseudo_id, argument,
                                       {.parent = inherited,
                                        .layout_parent = inherited,
                                        .root = &root,
                                        .originating = &style},
                                       *this);
  } else {
    result = ResolvePseudoElementStyle(
        element, pseudo_id, argument,
        {.parent = parent ? *parent : style,
         .layout_parent = LayoutParentOfPseudoElement(element, pseudo_id),
         .root = &root},
        *this, positioning);
  }
  if (result->GetPositionTryFallbacks() || result->HasAnchorFunctions()) {
    SetStyleAffectedByLayout();
  }
  KeepOldStyle(element, pseudo_id);
  scoped_refptr<const ComputedStyle>& cached =
      element
          .EnsurePseudoElementStyles()[{pseudo_id, std::u16string(argument)}];
  cached = std::move(result);
  return *cached;
}

scoped_refptr<const ComputedStyle> StyleEngine::StyleForPseudoElement(
    Element& element,
    PseudoId pseudo_id,
    const ComputedStyle& parent) {
  DCHECK(!IsHighlightPseudoElement(pseudo_id));
  return ResolvePseudoElementStyle(
      element, pseudo_id, /*argument=*/{},
      {.parent = parent,
       .layout_parent = parent,
       .root = document_->DocumentElement()->ComputedStyleOf(version_)},
      *this);
}

}  // namespace mitto
