// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Google Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All rights
// reserved.
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2003-2011, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc.
// All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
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
// Copyright (C) 2015 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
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
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder.h
// Upstream: third_party/blink/renderer/core/dom/layout_tree_builder.cc
// Upstream: third_party/blink/renderer/core/css/style_engine.cc
// Upstream: third_party/blink/renderer/core/dom/container_node.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/dom/element.h
// Upstream: third_party/blink/renderer/core/dom/first_letter_pseudo_element.cc
// Upstream: third_party/blink/renderer/core/dom/node.cc
// Upstream: third_party/blink/renderer/core/dom/text.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_legend_element.cc
// Upstream: third_party/blink/renderer/core/html/html_slot_element.cc
// Upstream: third_party/blink/renderer/core/layout/layout_shift_tracker.cc

#include "mitto/dom/layout_tree_builder.h"

#include <algorithm>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/adapters.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/animation/css_animations.h"
#include "mitto/dom/animation/element_animations.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/counter_directives.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/first_letter_pseudo_element.h"
#include "mitto/dom/frame_scrolling.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/layout_shift_tracker.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/text.h"
#include "mitto/dom/whitespace_attacher.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_object_factory.h"
#include "mitto/layout/layout_shifts.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/svg/layout_svg_inline_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace traversal = layout_tree_builder_traversal;

namespace {

// StyleEngine::MarkCountersDirty().
void MarkCountersChanged(const Document& document) {
  To<LayoutView>(*document.BoxState().box).GetBoxTree()->SetCountersChanged();
}

// Where Element::UpdateFirstLetterPseudoElement() is called from.
enum class StyleUpdatePhase {
  kRebuildLayoutTree,
  kAttachLayoutTree,
};

// IsASCIISpace().
bool IsSpace(char16_t c) {
  return c == u' ' || (c >= u'\t' && c <= u'\r');
}

bool EndsWithWhitespace(std::u16string_view text) {
  return !text.empty() && IsSpace(text.back());
}

bool CanHaveWhitespaceChildren(const ComputedStyle& style,
                               const AttachContext& context) {
  const LayoutObject& parent = *context.parent;
  if (parent.IsTable() || parent.IsTableRow() || parent.IsTableSection() ||
      parent.IsLayoutTableCol() || parent.IsFrameSet() ||
      parent.IsFlexibleBox() || parent.IsLayoutGrid() || parent.IsSVGRoot() ||
      parent.IsSVGContainer() || parent.IsSVGImage() || parent.IsSVGShape()) {
    if (!context.use_previous_in_flow || !context.previous_in_flow ||
        !context.previous_in_flow->IsText()) {
      return false;
    }
    return ShouldPreserveBreaks(style.GetWhiteSpaceCollapse()) ||
           !EndsWithWhitespace(
               To<LayoutText>(context.previous_in_flow)->TransformedText());
  }
  return true;
}

bool TextLayoutObjectIsNeeded(const Text& text,
                              const AttachContext& context,
                              const ComputedStyle& style) {
  const LayoutObject& parent = *context.parent;
  if (!parent.CanHaveChildren()) {
    return false;
  }
  if (text.IsEditingText()) {
    return true;
  }
  if (text.Data().empty()) {
    return false;
  }
  if (style.Display() == EDisplay::kNone) {
    return false;
  }
  if (!ContainsOnlyWhitespaceOrEmpty(text)) {
    return true;
  }
  if (!CanHaveWhitespaceChildren(style, context)) {
    return false;
  }
  // pre-wrap in SVG never makes layoutObject.
  if (style.ShouldPreserveWhiteSpaces() && style.ShouldWrapLine() &&
      parent.IsSVG()) {
    return false;
  }
  // pre/pre-wrap/pre-line always make layoutObjects.
  if (ShouldPreserveBreaks(style.GetWhiteSpaceCollapse())) {
    return true;
  }
  if (!context.use_previous_in_flow) {
    return false;
  }
  if (!context.previous_in_flow) {
    return parent.IsLayoutInline();
  }
  if (context.previous_in_flow->IsText()) {
    return !EndsWithWhitespace(
        To<LayoutText>(context.previous_in_flow)->TransformedText());
  }
  return context.previous_in_flow->IsInline() &&
         !context.previous_in_flow->IsBR();
}

PseudoElement* AsPseudoElement(Element& element) {
  return element.GetPseudoId() == kPseudoIdNone
             ? nullptr
             : static_cast<PseudoElement*>(&element);
}

// LayoutTreeBuilder::NextLayoutObject().
LayoutObject* NextLayoutObject(const Node& node, AttachContext& context) {
  if (!context.next_sibling_valid) {
    context.next_sibling = traversal::NextSiblingLayoutObject(node);
    context.next_sibling_valid = true;
  }
  return context.next_sibling;
}

// LayoutTreeBuilderForElement::CreateLayoutObject().
void CreateLayoutObjectFor(Element& element,
                           const ComputedStyle& style,
                           AttachContext& context) {
  DCHECK(!element.GetLayoutObject());
  const bool is_in_top_layer = traversal::IsRenderedInTopLayer(element, style);
  LayoutObject& parent =
      is_in_top_layer ? *context.parent->View() : *context.parent;
  if (!parent.CanHaveChildren() || (element.GetPseudoId() != kPseudoIdNone &&
                                    !CanHaveGeneratedChildren(parent))) {
    return;
  }
  // A control or a replaced element is no list item, whatever its `display`.
  if (element.GetPseudoId() == kPseudoIdMarker && !parent.IsListItem()) {
    return;
  }
  // If we are in the top layer and the parent layout object without top layer
  // adjustment can't have children, then don't render.
  // https://github.com/w3c/csswg-drafts/issues/6939#issuecomment-1016671534
  if (is_in_top_layer && !context.parent->CanHaveChildren() &&
      element.GetPseudoId() != kPseudoIdBackdrop) {
    return;
  }
  LayoutObject* const new_layout_object =
      element.GetPseudoId() == kPseudoIdFirstLetter
          ? static_cast<FirstLetterPseudoElement&>(element).CreateLayoutObject(
                style)
          : CreateLayoutObject(element, style);
  if (!new_layout_object) {
    return;
  }
  if (!parent.IsChildAllowed(new_layout_object, style)) {
    new_layout_object->Destroy();
    return;
  }
  // Make sure the LayoutObject already knows it's a descendant of a multicol
  // container before we set the style for the first time. Otherwise code using
  // IsInsideMulticol() in the StyleWillChange and StyleDidChange will fail.
  new_layout_object->SetIsInsideMulticol(parent.IsInsideMulticol());

  LayoutObject* const next_layout_object =
      is_in_top_layer ? traversal::NextInTopLayer(element)
                      : NextLayoutObject(element, context);
  element.BoxState().box = new_layout_object;
  new_layout_object->SetStyle(base::WrapRefCounted(&style));
  parent.AddChild(new_layout_object, next_layout_object);
  if (new_layout_object->IsStickyPositioned()) {
    parent.View()->SetHasStickyBoxes(true);
  }
  if (style.ScrollInitialTarget() != EScrollInitialTarget::kNone) {
    element.GetDocument().SetMayHaveScrollInitialTarget();
  }
}

// LayoutTreeBuilderForText::CreateInlineWrapperForDisplayContentsIfNeeded(),
// with the style of the wrapper, which is null for none.
LayoutObject* CreateInlineWrapperForDisplayContents(
    Text& text,
    const scoped_refptr<const ComputedStyle>& wrapper_style,
    AttachContext& context) {
  // Text nodes which are children of display:contents element which modifies
  // inherited properties, need to have an anonymous inline wrapper having those
  // inherited properties because the layout code expects the LayoutObject
  // parent of text nodes to have the same inherited properties.
  LayoutObject* const inline_wrapper =
      LayoutInline::CreateAnonymous(text.GetDocument(), wrapper_style);
  if (!context.parent->IsChildAllowed(inline_wrapper, *wrapper_style)) {
    inline_wrapper->Destroy();
    return nullptr;
  }
  context.parent->AddChild(inline_wrapper, NextLayoutObject(text, context));
  return inline_wrapper;
}

// Text::CreateLayoutObject().
LayoutText* MakeLayoutText(Text& text) {
  const Node* const parent = text.ParentOrShadowHostNode();
  if (IsSVGElement(parent) && !IsSVGElementNamed(parent, u"foreignObject")) {
    return bindings::MakeGarbageCollected<LayoutSVGInlineText>(&text,
                                                               text.Data());
  }
  return bindings::MakeGarbageCollected<LayoutText>(&text, text.Data());
}

// LayoutTreeBuilderForText::CreateLayoutObject().
void CreateLayoutObjectFor(Text& text,
                           const ComputedStyle& style_from_parent,
                           AttachContext& context) {
  DCHECK(!text.GetLayoutObject());
  LayoutObject* parent = context.parent;
  LayoutObject* next_layout_object = NextLayoutObject(text, context);
  scoped_refptr<const ComputedStyle> style =
      base::WrapRefCounted(&style_from_parent);
  // StyleResolver::CreateInheritedDisplayContentsStyleIfNeeded(). If the parent
  // element is not a display:contents element, the style and the parent style
  // will be the same ComputedStyle object.
  if (style.get() != &parent->Style() &&
      !style->InheritedEqual(parent->Style())) {
    style = CreateAnonymousStyle(*style, EDisplay::kInline);
    if (LayoutObject* const wrapper =
            CreateInlineWrapperForDisplayContents(text, style, context)) {
      parent = wrapper;
      next_layout_object = nullptr;
    }
  }

  LayoutText* const new_layout_object = MakeLayoutText(text);
  if (!parent->IsChildAllowed(new_layout_object, *style)) {
    new_layout_object->Destroy();
    return;
  }
  // Make sure the LayoutObject already knows it's a descendant of a multicol
  // container before we set the style for the first time. Otherwise code using
  // IsInsideMulticol() in the StyleWillChange and StyleDidChange will fail.
  new_layout_object->SetIsInsideMulticol(parent->IsInsideMulticol());
  text.BoxState().box = new_layout_object;
  new_layout_object->SetStyle(std::move(style));
  parent->AddChild(new_layout_object, next_layout_object);
}

// The style that a text in `parent` has. The root element's box may have
// another writing mode than its style, which its texts go by too.
const ComputedStyle& StyleForTextIn(const Element& parent) {
  const LayoutObject* const layout_object = parent.GetLayoutObject();
  return layout_object && layout_object->IsDocumentElement()
             ? layout_object->Style()
             : *parent.BoxStyle();
}

void AttachText(Text& text, AttachContext& context) {
  const Element* const parent = traversal::ParentElement(text);
  if (!context.parent || !parent || !parent->BoxStyle()) {
    return;
  }
  const ComputedStyle& style = StyleForTextIn(*parent);
  if (TextLayoutObjectIsNeeded(text, context, style)) {
    CreateLayoutObjectFor(text, style, context);
    context.previous_in_flow = text.GetLayoutObject();
  }
}

void UpdateFirstLetterPseudoElement(Element& element, StyleUpdatePhase phase);

void AttachElement(Element& element, AttachContext& context) {
  const ComputedStyle* const style = element.BoxStyle();
  if (!style) {
    return;
  }
  PseudoElement* const pseudo_element = AsPseudoElement(element);
  AttachContext children_context(context);
  if (context.parent) {
    CreateLayoutObjectFor(
        element, pseudo_element ? *pseudo_element->LayoutStyle(*style) : *style,
        context);
    if (LayoutObject* const layout_object = element.GetLayoutObject()) {
      children_context.previous_in_flow = nullptr;
      children_context.parent = layout_object;
      children_context.next_sibling = nullptr;
      children_context.next_sibling_valid = true;
      if (HasContentThatWaits(element, *layout_object)) {
        element.GetDocument().GetStyleEngine()->SetHadLayoutUpgradeInBlink();
      }
    } else if (style->Display() != EDisplay::kContents) {
      // The layout object creation was suppressed for other reasons than
      // being display:none or display:contents (E.g.
      // LayoutObject::CanHaveChildren() returning false). Make sure we don't
      // attempt to create LayoutObjects further down the subtree.
      children_context.parent = nullptr;
    }
    // For display:contents elements, we keep the previous_in_flow,
    // next_sibling, and parent, in the context for attaching children.
  }
  children_context.use_previous_in_flow = true;

  for (Node* const child : traversal::Children(element)) {
    AttachLayoutTree(*child, children_context);
  }

  if (LayoutObject* const layout_object = element.GetLayoutObject()) {
    if (layout_object->AffectsWhitespaceSiblings()) {
      context.previous_in_flow = layout_object;
    }
    if (pseudo_element) {
      pseudo_element->AttachContent();
      if (pseudo_element->HasCounters()) {
        MarkCountersChanged(element.GetDocument());
      }
    }
  } else {
    context.previous_in_flow = children_context.previous_in_flow;
  }
  // Element::AttachSucceedingPseudoElements().
  if (!pseudo_element) {
    UpdateFirstLetterPseudoElement(element,
                                   StyleUpdatePhase::kAttachLayoutTree);
  }
  element.DidAttachBoxes();
}

// FirstLetterPseudoElement::AttachLayoutTree(): its box goes before the text
// whose first letter it takes.
void AttachFirstLetter(FirstLetterPseudoElement& first_letter) {
  LayoutText* const first_letter_text =
      FirstLetterPseudoElement::FirstLetterTextLayoutObject(first_letter);
  // The FirstLetterPseudoElement should have been removed in
  // Element::UpdateFirstLetterPseudoElement(). However if there existed a first
  // letter before updating it, the layout tree will be different after
  // DetachLayoutTree() called right before this method.
  // If there is a bug in FirstLetterTextLayoutObject(), we might end up with
  // null here. DCHECKing here, but handling the null pointer below to avoid
  // crashes.
  DCHECK(first_letter_text);

  AttachContext first_letter_context;
  first_letter_context.next_sibling = first_letter_text;
  first_letter_context.next_sibling_valid = true;
  if (first_letter_text) {
    first_letter_context.parent = first_letter_text->Parent();
  }
  AttachElement(first_letter, first_letter_context);
  if (first_letter_text && first_letter.GetLayoutObject()) {
    first_letter.AttachFirstLetterTextLayoutObjects(first_letter_text);
  }
  first_letter.BoxState().needs_reattach = false;
}

// FirstLetterPseudoElement::DetachLayoutTree(), with its boxes: the rest of
// its text becomes the whole text again.
void DetachFirstLetter(FirstLetterPseudoElement& first_letter) {
  first_letter.DetachLayoutTree();
  if (LayoutObject* const layout_object = first_letter.GetLayoutObject()) {
    layout_object->DestroyAndCleanupAnonymousWrappers();
    first_letter.BoxState().box = nullptr;
  }
}

// Element::DetachPseudoElement() for ::first-letter, which goes first, before
// the boxes that it may be in.
void DetachFirstLetterOf(Element& element) {
  if (PseudoElement* const first_letter =
          element.GetPseudoElement(kPseudoIdFirstLetter)) {
    DetachFirstLetter(static_cast<FirstLetterPseudoElement&>(*first_letter));
  }
}

// Element::CanGeneratePseudoElement() for ::first-letter.
bool CanGenerateFirstLetter(const Element& element) {
  if (element.NamespaceURI() == html_names::kSvgNamespace) {
    return false;
  }
  const ComputedStyle* const style = element.BoxStyle();
  return style && style->Display() != EDisplay::kNone &&
         !style->IsEnsuredInDisplayNone() &&
         style->HasPseudoElementStyle(kPseudoIdFirstLetter) &&
         style->Display() != EDisplay::kContents;
}

// PseudoElementLayoutObjectIsNeeded() for ::first-letter.
bool FirstLetterLayoutObjectIsNeeded(const ComputedStyle* pseudo_style) {
  return pseudo_style && pseudo_style->Display() != EDisplay::kNone;
}

void ClearFirstLetter(Element& element) {
  DetachFirstLetterOf(element);
  element.SetPseudoElement(kPseudoIdFirstLetter, nullptr);
}

// Element::CreatePseudoElementIfNeeded() for ::first-letter.
FirstLetterPseudoElement* CreateFirstLetterIfNeeded(Element& element) {
  if (!CanGenerateFirstLetter(element)) {
    return nullptr;
  }
  if (!FirstLetterPseudoElement::FirstLetterTextLayoutObject(element)) {
    return nullptr;
  }
  auto* const first_letter =
      bindings::MakeGarbageCollected<FirstLetterPseudoElement>(element);
  element.SetPseudoElement(kPseudoIdFirstLetter, first_letter);
  scoped_refptr<const ComputedStyle> pseudo_style =
      first_letter->CustomStyleForLayoutObject(
          *element.GetDocument().GetStyleEngine());
  if (!FirstLetterLayoutObjectIsNeeded(pseudo_style.get())) {
    element.SetPseudoElement(kPseudoIdFirstLetter, nullptr);
    return nullptr;
  }
  first_letter->SetBoxStyle(std::move(pseudo_style));
  return first_letter;
}

// Whether the box of ::first-letter is to be another one for its new style.
bool FirstLetterNeedsReattach(const ComputedStyle& old_style,
                              const ComputedStyle& new_style) {
  return old_style.Display() != new_style.Display() ||
         old_style.IsFloating() != new_style.IsFloating() ||
         old_style.HasOutOfFlowPosition() != new_style.HasOutOfFlowPosition() ||
         old_style.InitialLetter().IsNormal() !=
             new_style.InitialLetter().IsNormal();
}

// Element::UpdateFirstLetterPseudoElement(), with the attachment of the
// pseudo-element that comes after it: in Element::AttachLayoutTree() and in
// Element::RebuildFirstLetterLayoutTree().
//
// Blink also comes here from the style recalc, once the children of the
// element have their styles, by the boxes that the children have then. Here
// that waits for the rebuild, which BoxTree::DidUpdateStyle() asks for, and
// in which the children have their new boxes too.
void UpdateFirstLetterPseudoElement(Element& element, StyleUpdatePhase phase) {
  // HasPseudoElementStyle() is a cheap necessary condition for the virtual
  // CanGeneratePseudoElement(kPseudoIdFirstLetter) call, and is false for the
  // vast majority of elements.
  const ComputedStyle* const style = element.BoxStyle();
  auto* first_letter = static_cast<FirstLetterPseudoElement*>(
      element.GetPseudoElement(kPseudoIdFirstLetter));
  if (!first_letter &&
      !(style && style->HasPseudoElementStyle(kPseudoIdFirstLetter) &&
        CanGenerateFirstLetter(element))) {
    return;
  }

  // In order to know if an element generates a ::first-letter element, we need
  // to know if:
  //
  // * The element generates a block level box to which ::first-letter applies.
  // * The element's layout subtree generates any first letter text.
  // * None of the descendant blocks generate a ::first-letter element.
  //   (This is not correct according to spec as all block containers should be
  //   able to generate ::first-letter elements around the first letter of the
  //   first formatted text, but Blink is only supporting a single
  //   ::first-letter element which is the innermost block generating a
  //   ::first-letter).
  if (!first_letter) {
    if (FirstLetterPseudoElement* const created =
            CreateFirstLetterIfNeeded(element)) {
      AttachFirstLetter(*created);
    }
    return;
  }

  if (!CanGenerateFirstLetter(element)) {
    ClearFirstLetter(element);
    return;
  }

  LayoutObject* const remaining_text_layout_object =
      FirstLetterPseudoElement::FirstLetterTextLayoutObject(*first_letter);

  if (!remaining_text_layout_object) {
    ClearFirstLetter(element);
    return;
  }

  const bool text_node_changed =
      remaining_text_layout_object != first_letter->RemainingTextLayoutObject();

  if (phase == StyleUpdatePhase::kAttachLayoutTree) {
    // RemainingTextLayoutObject should have been cleared from DetachLayoutTree.
    DCHECK(!first_letter->RemainingTextLayoutObject());
    DCHECK(text_node_changed);
    scoped_refptr<const ComputedStyle> pseudo_style =
        first_letter->CustomStyleForLayoutObject(
            *element.GetDocument().GetStyleEngine());
    if (!FirstLetterLayoutObjectIsNeeded(pseudo_style.get())) {
      ClearFirstLetter(element);
      return;
    }
    first_letter->SetBoxStyle(std::move(pseudo_style));
    AttachFirstLetter(*first_letter);
    return;
  }

  // Remaining text part should be next to first-letter pseudo-element.
  // See http://crbug.com/984389 for details.
  bool reattach =
      text_node_changed || remaining_text_layout_object->PreviousSibling() !=
                               first_letter->GetLayoutObject();

  // FirstLetterPseudoElement::RecalcStyle().
  scoped_refptr<const ComputedStyle> pseudo_style =
      first_letter->CustomStyleForLayoutObject(
          *element.GetDocument().GetStyleEngine());
  if (!FirstLetterLayoutObjectIsNeeded(pseudo_style.get())) {
    ClearFirstLetter(element);
    return;
  }
  const scoped_refptr<const ComputedStyle> old_style(first_letter->BoxStyle());
  reattach = reattach || !old_style || !first_letter->GetLayoutObject() ||
             FirstLetterNeedsReattach(*old_style, *pseudo_style);
  first_letter->SetBoxStyle(pseudo_style);
  if (reattach) {
    DetachFirstLetter(*first_letter);
    AttachFirstLetter(*first_letter);
    return;
  }
  // The box gives the style to the letter, as PseudoElement::DidRecalcStyle()
  // does.
  first_letter->GetLayoutObject()->SetStyle(std::move(pseudo_style));
}

// LayoutShiftTracker::ReattachHookScope: while a node gets another box in place
// of the one it has, and so does what is in it, where the old ones were is
// handed on to the new ones, as nothing need have moved.
class ReattachHookScope {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit ReattachHookScope(const Node& node) : outer_(top_) {
    LayoutShiftTracker* const tracker =
        node.GetDocument().GetLayoutShiftTracker();
    LayoutShifts* const shifts = tracker ? tracker->GetShifts() : nullptr;
    if (shifts && node.GetLayoutObject()) {
      shifts_ = shifts;
      top_ = this;
    }
  }
  ReattachHookScope(const ReattachHookScope&) = delete;
  ReattachHookScope& operator=(const ReattachHookScope&) = delete;
  ~ReattachHookScope() { top_ = outer_; }

  static void NotifyDetach(const Node& node) {
    if (!node.GetLayoutObject()) {
      return;
    }
    const Document& document = node.GetDocument();
    LayoutShiftTracker* const tracker = document.GetLayoutShiftTracker();
    if (tracker && document.StatePreservingAtomicMoveInProgress()) {
      tracker->WillMoveBox(node);
      return;
    }
    if (!top_) {
      return;
    }
    if (const std::optional<LayoutShifts::Geometry> geometry =
            top_->shifts_->GeometryOf(*node.GetLayoutObject())) {
      top_->geometries_before_detach_.insert_or_assign(&node, *geometry);
    }
  }

  static void NotifyAttach(const Node& node) {
    if (!node.GetLayoutObject() || !node.GetLayoutObject()->IsBox()) {
      return;
    }
    if (LayoutShiftTracker* const tracker =
            node.GetDocument().GetLayoutShiftTracker()) {
      tracker->DidAttachMovedBox(node);
    }
    if (!top_) {
      return;
    }
    const auto found = top_->geometries_before_detach_.find(&node);
    if (found != top_->geometries_before_detach_.end()) {
      top_->shifts_->SetGeometry(*node.GetLayoutObject(), found->second);
    }
  }

 private:
  static ReattachHookScope* top_;

  ReattachHookScope* const outer_;
  LayoutShifts* shifts_ = nullptr;
  // The nodes stay where they are in the tree, and so do the pseudo-elements.
  CPPGC_PLUGIN_IGNORE("The tree holds them until they have boxes again.")
  std::unordered_map<const Node*, LayoutShifts::Geometry>
      geometries_before_detach_;
};

ReattachHookScope* ReattachHookScope::top_ = nullptr;

void DestroyBoxOf(Node& node) {
  if (LayoutObject* const layout_object = node.GetLayoutObject()) {
    ReattachHookScope::NotifyDetach(node);
    layout_object->DestroyAndCleanupAnonymousWrappers();
    node.BoxState().box = nullptr;
  }
}

// Node::DetachLayoutTree() for the time until AttachLayoutTree(): only the
// boxes go.
void DestroyBoxesIn(Node& node) {
  if (node.IsElementNode()) {
    DetachFirstLetterOf(static_cast<Element&>(node));
    for (Node* const child : traversal::Children(static_cast<Element&>(node))) {
      DestroyBoxesIn(*child);
    }
  }
  DestroyBoxOf(node);
}

// Element::DetachLayoutTree() for UserActionElementSet, once the boxes of
// `node` are gone. Those in it that Detach() did not come to are in
// `display: none`, which leaves them hovered until the next hit test, and
// active until the button comes up.
void EndUserActionIn(Node& node) {
  if (!node.IsElementNode()) {
    return;
  }
  auto& element = static_cast<Element&>(node);
  if (!element.IsHovered() && !element.IsActive() && !element.InActiveChain()) {
    return;
  }
  if (const ShadowRoot* const shadow_root = element.GetShadowRoot()) {
    for (Node* child = shadow_root->FirstChild(); child;
         child = child->NextSibling()) {
      EndUserActionIn(*child);
    }
  }
  for (Node* child = element.FirstChild(); child;
       child = child->NextSibling()) {
    EndUserActionIn(*child);
  }
  element.GetDocument().HoveredElementDetached(element);
  element.GetDocument().ActiveChainNodeDetached(element);
  element.ClearHoveredAndActive();
}

// The pseudo-elements of `element` go with its boxes, unless they are still
// there in Blink and an animation plays on them, which would not go on with
// those that come in their place.
void DetachPseudoElements(Element& element, bool keeps_animated) {
  if (!keeps_animated) {
    element.ClearPseudoElements();
    return;
  }
  for (const PseudoId pseudo_id : kElementChildPseudoOrder) {
    if (pseudo_id == kPseudoIdNone) {
      continue;
    }
    if (!HasPseudoElementAnimations(element, pseudo_id)) {
      element.SetPseudoElement(pseudo_id, nullptr);
    } else if (PseudoElement* const pseudo_element =
                   element.GetPseudoElement(pseudo_id)) {
      // It lost this along with its box.
      pseudo_element->BoxState().parent = &element;
    }
  }
}

// In Blink the element still has `style`, which a transition starts from once
// it has a box again.
void KeepStyleForTransitions(Element& element, const ComputedStyle& style) {
  const PseudoId pseudo_id = element.GetPseudoId();
  if (!element.GetDocument().MayAnimateStyles() ||
      !CssAnimations::Supports(pseudo_id)) {
    return;
  }
  Element* const styled =
      pseudo_id == kPseudoIdNone ? &element : traversal::ParentElement(element);
  if (!styled) {
    return;
  }
  styled->EnsureElementAnimations()
      .EnsureCssAnimations(*styled, pseudo_id)
      .SetStyleWithoutBox(base::WrapRefCounted(&style));
}

// Node::DetachLayoutTree() otherwise. `parent` becomes the nearest box around
// the last one that went that is not anonymous.
void Detach(Node& node, DetachKind kind, LayoutObject*& parent) {
  NodeBoxState& state = node.BoxState();
  const bool had_box = node.GetLayoutObject();
  bool keeps_place = false;
  if (node.IsElementNode()) {
    auto& element = static_cast<Element&>(node);
    DetachFirstLetterOf(element);
    const bool keeps_own_animations = kind == DetachKind::kKeepAnimations;
    // DisplayLockContext::DetachDescendantTopLayerElements(), which goes
    // through none of the documents in there.
    const bool leaves_top_layer = kind == DetachKind::kHidden &&
                                  pseudo_class_state::IsInTopLayer(element) &&
                                  !element.GetDocument().IsInHiddenFrame();
    if (keeps_own_animations || leaves_top_layer) {
      kind = DetachKind::kReattach;
    }
    for (Node* const child : traversal::Children(element)) {
      Detach(*child, kind, parent);
    }
    if (element.GetShadowRoot()) {
      // Those that it had before it got the shadow root.
      for (Node* child = element.FirstChild(); child;
           child = child->NextSibling()) {
        if (child->BoxState().parent.Get() == &element) {
          Detach(*child, kind, parent);
        }
      }
    }
    if (element.HasHTMLTagName(u"slot")) {
      static_cast<HTMLSlotElement&>(element).BoxChildren().clear();
    }
    // In Blink, moveBefore() leaves the boxes until the next style.
    const bool keeps_all_animations =
        kind == DetachKind::kHidden ||
        element.GetDocument().StatePreservingAtomicMoveInProgress();
    if (!keeps_all_animations && element.GetElementAnimations()) {
      element.GetDocument().GetStyleEngine()->CancelCssAnimationsOf(
          element, /*pseudo_elements_only=*/keeps_own_animations);
    }
    DetachPseudoElements(element, /*keeps_animated=*/keeps_all_animations);
    if (kind != DetachKind::kHidden) {
      element.ForgetContainerSize();
      element.ForgetScrollState();
    }
    if (kind == DetachKind::kForGood || kind == DetachKind::kForNewPlace) {
      element.ClearOutOfFlowData();
    } else if (kind == DetachKind::kReattach && element.GetOutOfFlowData()) {
      element.GetDocument().RequestLayoutInFrame(
          LayoutReason::kPositionFallbacks);
    }
    const ComputedStyle* const style = element.BoxStyle();
    if (style && (HasCounterDirectives(*style) || style->ContainsStyle())) {
      MarkCountersChanged(element.GetDocument());
    }
    if (style && keeps_all_animations) {
      KeepStyleForTransitions(element, *style);
    }
    if (style && kind == DetachKind::kReattach &&
        element.GetDocument().MayAnimateStyles() &&
        HidesContent(element, *style)) {
      // What it hid has no place among traversal::Children().
      element.GetDocument()
          .GetStyleEngine()
          ->CancelCssAnimationsInHiddenContent(element);
    }
    element.SetBoxStyle(nullptr);
    element.DidDetachBoxes();
    if (keeps_own_animations) {
      // So that it is found, to end them, when an element around it goes.
      keeps_place = true;
    }
  }
  if (const LayoutObject* const layout_object = node.GetLayoutObject()) {
    // HTMLLegendElement::DetachLayoutTree(): another one may take its place.
    if (kind != DetachKind::kHidden && layout_object->IsRenderedLegend()) {
      SetNeedsReattachLayoutTree(*layout_object->Parent()->GetElement());
    }
    parent = layout_object->Parent();
    while (parent && parent->IsAnonymous()) {
      parent = parent->Parent();
    }
    if (kind == DetachKind::kHidden && node.IsElementNode()) {
      // How the box goes along with its anchor is still as of the last frame
      // once a read brings the box back.
      auto& element = static_cast<Element&>(node);
      if (const auto* const box = DynamicTo<LayoutBox>(layout_object);
          box && box->GetScrollableArea()) {
        element.GetDocument().EnsureFrameScrolling().KeepQueriedStateOf(
            *box->GetScrollableArea());
      }
      AnchorPositionScrollData* const scroll_data =
          element.SwapAnchorPositionScrollData(nullptr);
      DestroyBoxOf(node);
      element.SwapAnchorPositionScrollData(scroll_data);
    } else {
      DestroyBoxOf(node);
    }
  }
  if (!keeps_place) {
    state.parent = nullptr;
  }
  state.needs_reattach = false;
  state.child_needs_reattach = false;
  state.is_hidden_content_open = false;
  state.is_box_hidden =
      kind == DetachKind::kHidden && (had_box || state.is_box_hidden);
  if (kind == DetachKind::kForGood) {
    EndUserActionIn(node);
  }
}

bool NeedsRebuildChildLayoutTrees(
    const Element& element,
    const WhitespaceAttacher& whitespace_attacher) {
  const LayoutObject* const layout_object = element.GetLayoutObject();
  return element.BoxState().child_needs_reattach ||
         (layout_object && layout_object->WhitespaceChildrenMayChange()) ||
         (whitespace_attacher.TraverseIntoDisplayContents() &&
          traversal::HasDisplayContentsStyle(element));
}

// Node::ReattachLayoutTree().
void ReattachLayoutTree(Node& node, AttachContext& context) {
  const ReattachHookScope reattach_scope(node);
  DestroyBoxesIn(node);
  AttachLayoutTree(node, context);
}

// ContainerNode::RebuildLayoutTreeForChild().
void RebuildLayoutTreeForChild(Node& child,
                               WhitespaceAttacher& whitespace_attacher) {
  if (child.IsElementNode()) {
    auto& element = static_cast<Element&>(child);
    if (NeedsRebuildLayoutTree(element, whitespace_attacher)) {
      RebuildLayoutTree(element, whitespace_attacher);
    } else {
      whitespace_attacher.DidVisitElement(element);
    }
    return;
  }
  auto& text = static_cast<Text&>(child);
  if (!text.BoxState().needs_reattach) {
    whitespace_attacher.DidVisitText(text);
    return;
  }
  // Text::RebuildTextLayoutTree().
  AttachContext context;
  context.parent = traversal::ParentLayoutObject(text);
  ReattachLayoutTree(text, context);
  whitespace_attacher.DidReattachText(text);
}

}  // namespace

void SetNeedsReattachLayoutTree(Node& node) {
  node.BoxState().needs_reattach = true;
  MarkAncestorsWithChildNeedsReattachLayoutTree(node);
}

void MarkAncestorsWithChildNeedsReattachLayoutTree(Node& node) {
  for (Element* ancestor = traversal::ParentElement(node);
       ancestor && !ancestor->BoxState().child_needs_reattach;
       ancestor = traversal::ParentElement(*ancestor)) {
    ancestor->BoxState().child_needs_reattach = true;
    if (ancestor->BoxState().needs_reattach) {
      break;
    }
  }
}

void AttachLayoutTree(Node& node, AttachContext& context) {
  // First, as boxes inside can go in front of this one in the top layer.
  node.BoxState().needs_reattach = false;
  if (node.IsElementNode()) {
    AttachElement(static_cast<Element&>(node), context);
  } else {
    AttachText(static_cast<Text&>(node), context);
  }
  node.BoxState().child_needs_reattach = false;
  node.BoxState().text_changed = false;
  ReattachHookScope::NotifyAttach(node);
}

void ReattachLayoutTreeChildren(Element& element) {
  DCHECK(element.GetLayoutObject());
  DetachFirstLetterOf(element);
  for (Node* const child : traversal::Children(element)) {
    DestroyBoxesIn(*child);
  }
  AttachContext context;
  context.parent = element.GetLayoutObject();
  context.next_sibling_valid = true;
  context.use_previous_in_flow = true;
  for (Node* const child : traversal::Children(element)) {
    AttachLayoutTree(*child, context);
  }
  if (element.GetPseudoId() == kPseudoIdNone) {
    UpdateFirstLetterPseudoElement(element,
                                   StyleUpdatePhase::kAttachLayoutTree);
  }
  element.BoxState().needs_reattach = false;
  element.BoxState().child_needs_reattach = false;
}

void DetachLayoutTree(Node& node, DetachKind kind) {
  if (!node.BoxState().parent) {
    DCHECK(!node.GetLayoutObject());
    if (kind == DetachKind::kForGood) {
      EndUserActionIn(node);
    }
    return;
  }
  LayoutObject* parent = nullptr;
  Detach(node, kind, parent);
  // StyleEngine::MarkForLayoutTreeChangesAfterDetach().
  if (!parent || !parent->GetElement()) {
    return;
  }
  Element& element = *parent->GetElement();
  // If there are no children left, no whitespace children may need
  // reattachment.
  if (!parent->WhitespaceChildrenMayChange() &&
      traversal::FirstChild(element)) {
    parent->SetWhitespaceChildrenMayChange(true);
    MarkAncestorsWithChildNeedsReattachLayoutTree(element);
  }
}

void ReattachLayoutTreeIfNeeded(Text& text, AttachContext& context) {
  const Element* const parent = traversal::ParentElement(text);
  const bool is_needed =
      context.parent && parent && parent->BoxStyle() &&
      TextLayoutObjectIsNeeded(text, context, *parent->BoxStyle());
  const bool has_layout_object = text.GetLayoutObject();
  if (is_needed == has_layout_object) {
    return;
  }
  if (is_needed) {
    CreateLayoutObjectFor(text, StyleForTextIn(*parent), context);
  } else {
    DestroyBoxOf(text);
  }
  text.BoxState().needs_reattach = false;
}

void UpdateTextLayoutObject(Text& text) {
  text.BoxState().text_changed = false;
  auto* const layout_text = To<LayoutText>(text.GetLayoutObject());
  // ShouldUpdateLayoutByReattaching().
  if (layout_text) {
    AttachContext context;
    context.parent = layout_text->Parent();
    // Changes of |text_node| may change first letter part, so we should
    // reattach. Note: When |text_node| is empty or holds collapsed whitespaces
    // |text_fragment_layout_object| represents first-letter part but it isn't
    // inside first-letter-pseudo-element. See http://crbug.com/978947
    const auto* const text_fragment_layout_object =
        DynamicTo<LayoutTextFragment>(layout_text);
    if (TextLayoutObjectIsNeeded(text, context, layout_text->Style()) &&
        !(text_fragment_layout_object &&
          (text_fragment_layout_object->GetFirstLetterPseudoElement() ||
           !text_fragment_layout_object->IsRemainingTextLayoutObject()))) {
      layout_text->SetText(text.Data());
      return;
    }
  }
  SetNeedsReattachLayoutTree(text);
}

bool NeedsRebuildLayoutTree(const Element& element,
                            const WhitespaceAttacher& whitespace_attacher) {
  return element.BoxState().needs_reattach ||
         NeedsRebuildChildLayoutTrees(element, whitespace_attacher);
}

void RebuildLayoutTree(Element& element,
                       WhitespaceAttacher& whitespace_attacher) {
  if (element.BoxState().needs_reattach) {
    AttachContext context;
    context.parent = traversal::ParentLayoutObject(element);
    ReattachLayoutTree(element, context);
    whitespace_attacher.DidReattachElement(element, context.previous_in_flow);
    return;
  }
  if (!NeedsRebuildChildLayoutTrees(element, whitespace_attacher)) {
    return;
  }

  // We create a local WhitespaceAttacher when rebuilding children of an
  // element with a LayoutObject since whitespace nodes do not rely on
  // layout objects further up the tree. Also, if this Element's layout
  // object is an out-of-flow box, in-flow children should not affect
  // whitespace siblings of the out-of-flow box. However, if this element is
  // a display:contents element. Continue using the passed in attacher as
  // display:contents children may affect whitespace nodes further up the
  // tree as they may be layout tree siblings.
  WhitespaceAttacher local_attacher;
  WhitespaceAttacher* child_attacher = &whitespace_attacher;
  LayoutObject* const layout_object = element.GetLayoutObject();
  if (layout_object || !traversal::HasDisplayContentsStyle(element)) {
    whitespace_attacher.DidVisitElement(element);
    if (layout_object && layout_object->WhitespaceChildrenMayChange()) {
      layout_object->SetWhitespaceChildrenMayChange(false);
      local_attacher.SetReattachAllWhitespaceNodes();
    }
    child_attacher = &local_attacher;
  }
  // This loop is deliberately backwards because we use insertBefore in the
  // layout tree, and want to avoid a potentially n^2 loop to find the insertion
  // point while building the layout tree.  Having us start from the last child
  // and work our way back means in the common case, we'll find the insertion
  // point in O(1) time.  See crbug.com/288225
  for (Node* const child : base::Reversed(traversal::Children(element))) {
    RebuildLayoutTreeForChild(*child, *child_attacher);
  }
  // Element::RebuildFirstLetterLayoutTree().
  if (element.GetPseudoId() == kPseudoIdNone) {
    UpdateFirstLetterPseudoElement(element,
                                   StyleUpdatePhase::kRebuildLayoutTree);
  }
  element.BoxState().child_needs_reattach = false;
}

bool ContainsOnlyWhitespaceOrEmpty(const Text& text) {
  return std::ranges::all_of(text.Data(), IsSpace);
}

}  // namespace mitto
