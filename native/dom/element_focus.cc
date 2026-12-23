// Copyright 2019 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Peter Kelly (pmk@post.com)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2007 David Smith (catfish.man@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
//           (C) 2007 Eric Seidel (eric@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2013 Apple Inc. All rights
// reserved.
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
// Copyright (C) 2009 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Antonio Gomes <tonikitoo@webkit.org>
//
// All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The focus of an element, as Blink's Element has it: whether it can have the
// focus, focus() and blur(), and the focus events that it fires.
//
// A Page has no display locks, as it paints nothing: an element in a subtree
// of `content-visibility: hidden` is as focusable as Blink makes it once the
// lock is activated. An element of SVG inside an svg element has no box in a
// Page (layout_object_factory.cc), so it can't have the focus, a Known Gap.
//
// Upstream: third_party/blink/renderer/core/dom/container_node.cc
// Upstream: third_party/blink/renderer/core/dom/element.cc
// Upstream: third_party/blink/renderer/core/dom/container_node.cc
// Upstream: third_party/blink/renderer/core/dom/user_action_element_traversal.h
// Upstream: third_party/blink/renderer/core/page/spatial_navigation.cc

#include <algorithm>
#include <optional>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/interfaces_without_class.h"
#include "mitto/bindings/known_gap.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/focus_controller.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/objects_behind.h"
#include "mitto/dom/popover_data.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/window.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace mitto {
namespace {

// FirstPositionInOrBeforeNode() of an editing host: its start, or the point
// before it for an element whose content editing passes over, such as an
// image or a form control, which no boundary point of a selection may be in
// (CanContainRangeEndPoint()).
SelectionPosition FirstPositionInOrBeforeElement(const Element& element) {
  static constexpr std::u16string_view kIgnoresContent[] = {
      u"br",    u"embed",  u"frame",    u"iframe", u"img",     u"input",
      u"meter", u"object", u"progress", u"select", u"textarea"};
  const bool ignores_content =
      std::ranges::any_of(kIgnoresContent,
                          [&](std::u16string_view name) {
                            return element.HasHTMLTagName(name);
                          }) ||
      (element.HasHTMLTagName(u"hr") && !element.HasChildren());
  Node* const parent = element.ParentNode();
  if (!ignores_content || !parent) {
    return {const_cast<Element*>(&element), 0};
  }
  uint32_t index = 0;
  for (const Node* sibling = element.PreviousSibling(); sibling;
       sibling = sibling->PreviousSibling()) {
    ++index;
  }
  return {parent, index};
}

// The place before what `node` itself shows of the host around it that a caret
// can stand before: the first character that a text renders, or an element
// that editing passes over. Null if there is none.
SelectionPosition RenderedPositionAt(Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!layout_object ||
      layout_object->Style().Visibility() != EVisibility::kVisible) {
    return {};
  }
  if (node.IsTextNode()) {
    const OffsetMapping* const mapping = OffsetMapping::GetFor(layout_object);
    const std::optional<uint32_t> offset =
        mapping ? mapping->StartOfNextNonCollapsedContent(node, 0)
                : std::nullopt;
    return offset ? SelectionPosition{&node, *offset} : SelectionPosition();
  }
  if (!node.IsElementNode()) {
    return {};
  }
  const SelectionPosition position =
      FirstPositionInOrBeforeElement(static_cast<const Element&>(node));
  return position.node == &node ? SelectionPosition() : position;
}

// Where Chrome reads the selection at an editing host's start, which
// CanonicalPositionOf() finds: before the first thing in it that a caret can
// stand before, or the start itself if there is none. Where an element that
// can't be edited comes first, it is the start of the block around that one,
// or null, for no selection, if the element is a block that shows something.
// The layout must be up to date.
SelectionPosition FirstCaretPositionIn(const Element& host) {
  const SelectionPosition start = FirstPositionInOrBeforeElement(host);
  if (start.node != &host) {
    return start;
  }
  for (Node* node = host.FirstChild(); node; node = node->NextInTree(&host)) {
    const LayoutObject* const layout_object = node->GetLayoutObject();
    if (layout_object && node->IsElementNode() && !IsEditable(*node)) {
      if (!layout_object->IsInline()) {
        for (Node* inner = node->FirstChild(); inner;
             inner = inner->NextInTree(node)) {
          if (!RenderedPositionAt(*inner).IsNull()) {
            return {};
          }
        }
      }
      Node* block = node->ParentNode();
      while (block != &host && (!block->GetLayoutObject() ||
                                block->GetLayoutObject()->IsInline())) {
        block = block->ParentNode();
      }
      return {block, 0};
    }
    const SelectionPosition position = RenderedPositionAt(*node);
    if (!position.IsNull()) {
      return position;
    }
  }
  return start;
}

// The element, if it is one that holds a frame: an iframe, a frame, an object
// or an embed.
const HTMLFrameOwnerElement* FrameOwnerOf(const Element& element) {
  if (element.HasHTMLTagName(u"iframe") || element.HasHTMLTagName(u"frame") ||
      element.HasHTMLTagName(u"object") || element.HasHTMLTagName(u"embed")) {
    return static_cast<const HTMLFrameOwnerElement*>(&element);
  }
  return nullptr;
}

// LayoutBox::HasScrollableOverflowX() and HasScrollableOverflowY(): the box
// lets the user scroll along the axis and has something to scroll to there.
bool HasScrollableOverflow(const LayoutBox& box, bool horizontal) {
  const ComputedStyle& style = box.Style();
  if (!box.HasNonVisibleOverflow() ||
      !(horizontal ? style.ScrollsOverflowX() : style.ScrollsOverflowY())) {
    return false;
  }
  const PhysicalRect padding_box = box.PhysicalPaddingBoxRect();
  PhysicalRect scrollable = box.ScrollableOverflowRect();
  scrollable.UniteEvenIfEmpty(padding_box);
  return horizontal ? scrollable.Width() != padding_box.Width()
                    : scrollable.Height() != padding_box.Height();
}

// Element::IsCanvasOrInCanvasSubtree() and the canvas that it finds: the
// element or its nearest ancestor in the flat tree that is a canvas, through
// the elements of the frames that hold its document.
const Element* CanvasOf(const Element& element) {
  for (const Element* ancestor = &element; ancestor;) {
    if (ancestor->HasHTMLTagName(u"canvas")) {
      return ancestor;
    }
    if (const Element* const parent = ancestor->FlatTreeParentElement()) {
      ancestor = parent;
    } else if (ancestor->IsConnected()) {
      const Window* const window = ancestor->GetDocument().DefaultView();
      const Frame* const frame = window ? window->GetFrame() : nullptr;
      ancestor = frame ? frame->Owner() : nullptr;
    } else {
      break;
    }
  }
  return nullptr;
}

// FocusEvent::Create() for a FocusEvent that `target` dispatches: one that
// is composed and can't be canceled, whose view is the document's window,
// whose detail is 0 and whose relatedTarget is `related_target`, made in the
// realm of the document's window, or else in the current one, and fired
// trusted, as no class stands behind FocusEvent yet. Its sourceCapabilities
// is null, as for a script's focus() in Chrome.
void DispatchFocusEventOfType(Element& target,
                              const std::u16string& type,
                              bool bubbles,
                              Element* related_target) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  Window* const window = target.GetDocument().DefaultView();
  v8::Local<v8::Context> context;
  if (!window || !window->ContextOfGlobalProxy(isolate).ToLocal(&context)) {
    context = isolate->GetCurrentContext();
  }
  if (context.IsEmpty()) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  bindings::EventInit init;
  init.bubbles = bubbles;
  init.cancelable = false;
  init.composed = true;
  Event* const event = CreateEventOfInterface(
      bindings::V8FocusEvent::kWrapperTypeInfo, type, init);
  const v8::Local<v8::Object> dictionary =
      v8::Object::New(isolate, v8::Null(isolate), nullptr, nullptr, 0);
  const auto set = [&](const char* name, v8::Local<v8::Value> value) {
    return dictionary
        ->Set(context, v8::String::NewFromUtf8(isolate, name).ToLocalChecked(),
              value)
        .IsJust();
  };
  if (!set("view", window ? window->ToV8(isolate).As<v8::Value>()
                          : v8::Null(isolate).As<v8::Value>()) ||
      !set("relatedTarget", bindings::ToV8(isolate, related_target))) {
    return;
  }
  const v8::Local<v8::Value> wrapper = event->ToV8(isolate);
  if (wrapper->IsObject()) {
    bindings::InitializeEventOfInterface(
        isolate, wrapper.As<v8::Object>(),
        bindings::V8FocusEvent::kWrapperTypeInfo, dictionary);
  }
  event->SetTrusted(true);
  bindings::SetEventOfInterfaceAttribute(isolate, *event, "isTrusted",
                                         v8::True(isolate));
  target.DispatchEvent(event);
}

}  // namespace

Element* Element::UserActionElementParent() const {
  if (pseudo_class_state::IsInTopLayer(*this)) {
    return nullptr;
  }
  return FlatTreeParentElement();
}

void Element::FocusForBindings(const bindings::FocusOptions& options) {
  // BlockingFocusWithoutUserActivation is not in Chrome 157, so no frame is
  // named as the one that asks.
  Focus(FocusParams(SelectionBehaviorOnFocus::kRestore, FocusType::kScript,
                    options));
}

void Element::Focus() {
  Focus(FocusParams());
}

void Element::Focus(const FocusParams& params) {
  if (!IsConnected()) {
    return;
  }
  // Document::IsFocusAllowed() lets every frame of a document have it in
  // Chrome 157, as no permissions policy blocks it.
  Document& document = GetDocument();
  Frame* const frame = document.GetFrame();
  if (!frame || document.FocusedElement() == this ||
      !document.IsCurrentDocumentOfItsWindow()) {
    return;
  }
  // A frame whose document is being unloaded keeps the focus away.
  if (const HTMLFrameOwnerElement* const owner = FrameOwnerOf(*this)) {
    const Frame* const content_frame = owner->ContentFrame();
    const Window* const content_window =
        content_frame ? content_frame->DomWindow() : nullptr;
    if (content_window && content_window->HasDocument() &&
        content_window->GetDocument().GetLoadEventProgress() >=
            Document::LoadEventProgress::kPageHideInProgress) {
      return;
    }
  }
  // A script's focus() needs no user activation in a frame of no fenced
  // frame's tree, which every frame of a Page is.
  const FocusParams params_to_use(params.selection_behavior, params.type,
                                  params.options, params.focus_trigger);
  document.UpdateStyleAndLayoutTreeForElement(*this);
  if (!IsFocusable()) {
    // The focusing steps run again for the focusable area, with the caller's
    // FocusType.
    if (Element* const new_focus_target = GetFocusableArea()) {
      new_focus_target->Focus(
          FocusParams(SelectionBehaviorOnFocus::kReset, params_to_use.type,
                      params_to_use.options, params_to_use.focus_trigger));
    }
    return;
  }
  frame->GetFocusController().SetFocusedElement(this, frame, params_to_use);
}

void Element::Blur() {
  if (AdjustedFocusedElementInTreeScope() != this) {
    return;
  }
  Document& document = GetDocument();
  if (Frame* const frame = document.GetFrame()) {
    frame->GetFocusController().SetFocusedElement(nullptr, frame);
  } else {
    document.ClearFocusedElement();
  }
}

void Element::SetFocused(bool now_focused, FocusType focus_type) {
  // The host of each shadow tree that holds the element matches :focus too.
  if (ContainingShadowRoot()) {
    OwnerShadowHost()->SetFocused(now_focused, focus_type);
  }
  // A move of the page's focus invalidates :focus whatever the state was.
  if (IsFocused() == now_focused && focus_type != FocusType::kPage) {
    return;
  }
  if (focus_type == FocusType::kMouse) {
    GetDocument().SetHadKeyboardEvent(false);
  }
  is_focused_ = now_focused;
  FocusStateChanged();
}

void Element::FocusStateChanged() {
  PseudoStateChanged(CssPseudoType::kFocus);
  PseudoStateChanged(CssPseudoType::kFocusVisible);
  PseudoStateChanged(CssPseudoType::kFocusWithin);
}

void Element::SetHasFocusWithinUpToAncestor(bool has_focus_within,
                                            Element* ancestor) {
  for (Element* element = this; element && element != ancestor;
       element = element->UserActionElementParent()) {
    if (element->has_focus_within_ != has_focus_within) {
      element->has_focus_within_ = has_focus_within;
      // FocusWithinStateChanged().
      element->PseudoStateChanged(CssPseudoType::kFocusWithin);
    }
  }
}

// static
Element* Element::CommonUserActionAncestor(Element& a, Element& b) {
  if (&a == &b) {
    return &a;
  }
  if (&a.GetDocument() != &b.GetDocument()) {
    return nullptr;
  }
  int a_depth = 0;
  for (Element* element = &a; element;
       element = element->UserActionElementParent()) {
    if (element == &b) {
      return element;
    }
    ++a_depth;
  }
  int b_depth = 0;
  for (Element* element = &b; element;
       element = element->UserActionElementParent()) {
    if (element == &a) {
      return &a;
    }
    ++b_depth;
  }
  Element* a_iterator = &a;
  Element* b_iterator = &b;
  for (; a_depth > b_depth; --a_depth) {
    a_iterator = a_iterator->UserActionElementParent();
  }
  for (; b_depth > a_depth; --b_depth) {
    b_iterator = b_iterator->UserActionElementParent();
  }
  while (a_iterator) {
    if (a_iterator == b_iterator) {
      return a_iterator;
    }
    a_iterator = a_iterator->UserActionElementParent();
    b_iterator = b_iterator->UserActionElementParent();
  }
  return nullptr;
}

void Element::MovedFrom(Node& old_parent) {
  // The old parent can be the document.
  if (!old_parent.IsElementNode()) {
    return;
  }
  Element* const focused_element = GetDocument().FocusedElement();
  Element* const new_parent_element = ParentElement();
  Element& old_parent_element = static_cast<Element&>(old_parent);
  // Blink's needs a parent element for the moved one: no move into a
  // document leaves one that the focus is in.
  if (focused_element && new_parent_element &&
      old_parent_element.HasFocusWithin() && Contains(focused_element) &&
      &old_parent_element != new_parent_element) {
    Element* const common_ancestor =
        CommonUserActionAncestor(old_parent_element, *new_parent_element);
    old_parent_element.SetHasFocusWithinUpToAncestor(false, common_ancestor);
    new_parent_element->SetHasFocusWithinUpToAncestor(true, common_ancestor);
  }
}

void Element::AttributeChanged(const QualifiedName& name,
                               const std::u16string* old_value,
                               const std::u16string* new_value) {
  if (name.namespace_uri) {
    return;
  }
  // The focusgroup attribute's value is parsed once the element is in a
  // tree, as Blink's comment has it, and each time it changes after, its
  // removal too.
  if (name.local_name == u"focusgroup") {
    if (ParentNode()) {
      UpdateFocusgroup(new_value);
    }
    return;
  }
  // Blink's part for tabindex, which needs the style to tell whether the
  // element can still have the focus.
  if (name.local_name != u"tabindex" ||
      AdjustedFocusedElementInTreeScope() != this) {
    return;
  }
  GetDocument().UpdateStyleAndLayoutTreeForElement(*this);
  if (!IsFocusable() && !GetFocusableArea()) {
    Blur();
  }
}

bool Element::IsFocusable() const {
  return IsFocusableState() != FocusableState::kNotFocusable;
}

bool Element::IsMouseFocusable() const {
  const FocusableState state = Element::IsFocusableState();
  if (state == FocusableState::kNotFocusable) {
    return false;
  }
  // Any tabindex, and a default one of 0 or more, lets a click focus it, but
  // not a scroller's alone.
  if (HasTabIndexWasSetExplicitly() || DefaultTabIndex() >= 0) {
    return true;
  }
  return state != FocusableState::kKeyboardFocusableScroller;
}

bool Element::IsKeyboardFocusable() const {
  const FocusableState state = Element::IsFocusableState();
  if (state == FocusableState::kNotFocusable) {
    return false;
  }
  // A tabindex decides, and otherwise a scroller only counts as one.
  if (HasTabIndexWasSetExplicitly()) {
    return ReflectedIntegerAttribute(u"tabindex") >= 0;
  }
  if (state == FocusableState::kKeyboardFocusableScroller) {
    return IsKeyboardFocusableScroller();
  }
  return true;
}

Element::FocusableState Element::IsFocusableState() const {
  if (!IsConnected() || !IsFocusableStyle()) {
    return FocusableState::kNotFocusable;
  }
  return SupportsFocus();
}

Element::FocusableState Element::SupportsFocus() const {
  // An editing host is focusable, and any element with a tabindex but a host
  // that delegates its focus. The scroll markers that also are are no
  // elements of a Page, and spatial navigation is off.
  if (IsShadowHostWithDelegatesFocus()) {
    return FocusableState::kNotFocusable;
  }
  if (HasTabIndexWasSetExplicitly() || IsRootEditableElement(*this)) {
    return FocusableState::kFocusable;
  }
  if (CanBeKeyboardFocusableScroller()) {
    return FocusableState::kKeyboardFocusableScroller;
  }
  return FocusableState::kNotFocusable;
}

bool Element::IsFocusableStyle() const {
  Document& document = GetDocument();
  document.UpdateStyleAndLayoutTree();
  if (const LayoutObject* const layout_object = GetLayoutObject()) {
    return layout_object->Style().IsFocusable();
  }
  // DisplayContentsFocusable is not in Chrome 157. An element inside a canvas
  // that shows its drawing, which renders none of it, may have the focus as
  // long as its style and the canvas's let it.
  const Element* const canvas = CanvasOf(*this);
  if (!canvas) {
    return false;
  }
  const ComputedStyle* const style =
      const_cast<Element*>(this)->EnsureComputedStyle();
  if (!style || !style->IsFocusable()) {
    return false;
  }
  const LayoutObject* const canvas_box = canvas->GetLayoutObject();
  return canvas_box && canvas_box->IsLayoutReplaced() &&
         canvas_box->Style().IsFocusable();
}

bool Element::HasTabIndexWasSetExplicitly() const {
  // Blink's kTabIndexWasSetExplicitly: the attribute parses as an integer of
  // the HTML Standard.
  const std::u16string* const value = FindAttribute(u"tabindex");
  return value && ParseHTMLInteger(*value).has_value();
}

bool Element::IsShadowHostWithDelegatesFocus() const {
  return GetShadowRoot() && GetShadowRoot()->DelegatesFocus();
}

Element* Element::GetFocusableArea() const {
  if (!IsShadowHostWithDelegatesFocus()) {
    return nullptr;
  }
  Element* const focused_element = GetDocument().FocusedElement();
  if (focused_element &&
      IsShadowIncludingInclusiveAncestorOf(*focused_element)) {
    return focused_element;
  }
  return GetFocusDelegate();
}

namespace {

// ContainerNode::GetAutofocusDelegate() of `container`: the first element
// inside, in tree order, that has autofocus and a focusable area.
Element* AutofocusDelegateOf(const Node& container) {
  for (Node* node = container.FirstChild(); node;
       node = node->NextInTree(&container)) {
    if (!node->IsElementNode()) {
      continue;
    }
    auto& element = static_cast<Element&>(*node);
    if (!element.IsAutofocusable()) {
      continue;
    }
    if (element.IsFocusable()) {
      return &element;
    }
    if (Element* const area = element.GetFocusableArea()) {
      return area;
    }
  }
  return nullptr;
}

}  // namespace

Element* Element::GetAutofocusDelegate() const {
  return AutofocusDelegateOf(*this);
}

Element* Element::GetFocusDelegate() const {
  const ShadowRoot* const shadow_root = GetShadowRoot();
  if (shadow_root && !shadow_root->DelegatesFocus()) {
    return nullptr;
  }
  const Node& where_to_look = IsShadowHostWithDelegatesFocus()
                                  ? static_cast<const Node&>(*shadow_root)
                                  : static_cast<const Node&>(*this);
  if (Element* const autofocus_delegate = AutofocusDelegateOf(where_to_look)) {
    return autofocus_delegate;
  }
  // A dialog gives the focus at first only to an element that sequential
  // navigation could reach, not to one that only a click could.
  const bool is_dialog = HasHTMLTagName(u"dialog");
  for (Node* node = where_to_look.FirstChild(); node;
       node = node->NextInTree(&where_to_look)) {
    if (!node->IsElementNode()) {
      continue;
    }
    auto& descendant = static_cast<Element&>(*node);
    if (descendant.IsFocusable() &&
        (!is_dialog || FocusController::AdjustedTabIndex(descendant) >= 0)) {
      return &descendant;
    }
    if (Element* const area = descendant.GetFocusableArea()) {
      return area;
    }
  }
  return nullptr;
}

Element* Element::AdjustedFocusedElementInTreeScope() const {
  return IsConnected() || IsInShadowTree()
             ? GetDocument().AdjustedFocusedElementIn(TreeRoot())
             : nullptr;
}

bool Element::CanBeKeyboardFocusableScroller() const {
  // A scroller depends on the sizes that a layout gives.
  GetDocument().UpdateStyleAndLayout();
  // IsScrollableNode() with no direction: LayoutBox::IsUserScrollable().
  const LayoutObject* const layout_object = GetLayoutObject();
  const LayoutBox* const box = DynamicTo<LayoutBox>(layout_object);
  return box && (HasScrollableOverflow(*box, /*horizontal=*/true) ||
                 HasScrollableOverflow(*box, /*horizontal=*/false));
}

bool Element::IsKeyboardFocusableScroller() const {
  // A scroller that has the focus keeps it while focusable elements come
  // into it, as a scroll by the keyboard goes on.
  if (GetDocument().FocusedElement() == this) {
    return true;
  }
  return !ContainsKeyboardFocusableElementsSlow();
}

bool Element::ContainsKeyboardFocusableElementsSlow() const {
  // FlatTreeTraversal's descendants, in order.
  std::vector<Node*> stack = FlatTreeChildren(*this);
  std::reverse(stack.begin(), stack.end());
  while (!stack.empty()) {
    Node* const node = stack.back();
    stack.pop_back();
    if (!node->IsElementNode()) {
      continue;
    }
    const auto& element = static_cast<const Element&>(*node);
    if (element.IsKeyboardFocusable()) {
      return true;
    }
    std::vector<Node*> children = FlatTreeChildren(element);
    stack.insert(stack.end(), children.rbegin(), children.rend());
  }
  return false;
}

bool Element::IsAutofocusable() const {
  return (IsHTMLElement() || NamespaceURI() == html_names::kSvgNamespace) &&
         FindAttribute(u"autofocus");
}

void Element::EnqueueAutofocus() {
  if (!IsAutofocusable()) {
    return;
  }
  // A document that its window no longer shows has none, as Blink's
  // domWindow() is null once the document shut down.
  Document& document = GetDocument();
  Window* const window = document.DefaultView();
  if (!window || !document.IsCurrentDocumentOfItsWindow()) {
    return;
  }
  if (document.IsSandboxed(SandboxFlags::kAutomaticFeatures)) {
    window->AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Blocked autofocusing on a <",
                      base::UTF16ToUTF8(TagQName().ToString()),
                      "> element because the element's frame is sandboxed and "
                      "the 'allow-scripts' permission is not set."}));
    return;
  }
  // Frame::IsCrossOriginToOutermostMainFrame() of each frame from the
  // element's up.
  for (Frame* frame = document.GetFrame(); frame; frame = frame->Parent()) {
    const Window* const frame_window = frame->DomWindow();
    if (!frame_window || frame_window->CanAccessTop()) {
      continue;
    }
    window->AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Blocked autofocusing on a <",
                      base::UTF16ToUTF8(TagQName().ToString()),
                      "> element in a cross-origin subframe."}));
    return;
  }
  document.TopDocument().EnqueueAutofocusCandidate(*this);
}

bool Element::MayTriggerVirtualKeyboard() const {
  return IsEditable(*this);
}

void Element::DispatchFocusEvent(Element* old_focused_element, FocusType type) {
  DispatchFocusEventOfType(*this, u"focus", /*bubbles=*/false,
                           old_focused_element);
}

void Element::DispatchBlurEvent(Element* new_focused_element, FocusType type) {
  DispatchFocusEventOfType(*this, u"blur", /*bubbles=*/false,
                           new_focused_element);
}

void Element::DispatchFocusInEvent(const std::u16string& event_type,
                                   Element* old_focused_element,
                                   FocusType type) {
  DispatchFocusEventOfType(*this, event_type, /*bubbles=*/true,
                           old_focused_element);
}

void Element::DispatchFocusOutEvent(const std::u16string& event_type,
                                    Element* new_focused_element) {
  DispatchFocusEventOfType(*this, event_type, /*bubbles=*/true,
                           new_focused_element);
}

void Element::UpdateSelectionOnFocus(SelectionBehaviorOnFocus behavior,
                                     const bindings::FocusOptions& options) {
  if (behavior == SelectionBehaviorOnFocus::kNone) {
    return;
  }
  if (IsRootEditableElement(*this)) {
    // The document's selection collapses where the editing host's content
    // starts, unless it is in the host already, as in a frame that had the
    // focus before. The focus stays as it is.
    Document& document = GetDocument();
    if (!document.GetFrame()) {
      return;
    }
    FrameSelection& selection = document.EnsureFrameSelection();
    const SelectionInDomTree visible =
        selection.ComputeVisibleSelectionInDomTree();
    const SelectionPosition start = visible.ComputeStartPosition();
    if (!start.IsNull() && RootEditableElementOf(*start.node) == this) {
      return;
    }
    const SelectionPosition caret = FirstCaretPositionIn(*this);
    if (caret.IsNull()) {
      selection.Clear();
    } else {
      selection.SetSelection(SelectionInDomTree::Collapsed(caret));
    }
    // RevealSelection() unless `options` prevent it: no scrolling yet.
    return;
  }
  // ScrollRectToVisible() of the element's box, which leaves the scroll
  // offsets as they are: scrolling into view is not done yet (roadmap, M9).
}

HTMLElement* Element::GetOpenPopoverTarget() const {
  const Node& root = TreeRoot();
  if (!root.IsDocumentNode() && !root.IsShadowRoot()) {
    return nullptr;
  }
  HeapVector<HTMLElement>& invoked = GetDocument().InvokedPopovers();
  for (size_t i = 0; i < invoked.size(); ++i) {
    HTMLElement* const popover = invoked[i];
    if (popover->GetPopoverData()->invoker() != this ||
        !popover->PopoverOpen()) {
      continue;
    }
    // A popover that holds its own invoker would loop (crbug.com/542274292).
    for (const Node* ancestor = this; ancestor;
         ancestor = ancestor->FlatTreeParent()) {
      if (ancestor == popover) {
        return nullptr;
      }
    }
    return popover;
  }
  return nullptr;
}

Element* Element::GetFocusgroupLastFocused() const {
  if (focusgroup_data_.flags & FocusgroupFlags::kNoMemory) {
    return nullptr;
  }
  return focusgroup_last_focused_.Get();
}

void Element::UpdateFocusgroup(const std::u16string* input) {
  if (ShadowRoot* const shadow_root = ContainingShadowRoot()) {
    shadow_root->SetHasFocusgroupAttributeOnDescendant(true);
  }
  focusgroup_data_ =
      focusgroup::ParseFocusgroup(*this, input ? *input : std::u16string());
}

void Element::UpdateFocusgroupInShadowRootIfNeeded() {
  ShadowRoot* const shadow_root = GetShadowRoot();
  // Nothing to parse again if no element of the tree had the attribute. The
  // bit stays set when an element loses it, so it is reset here, for each
  // UpdateFocusgroup() to set again.
  if (!shadow_root->HasFocusgroupAttributeOnDescendant()) {
    return;
  }
  shadow_root->SetHasFocusgroupAttributeOnDescendant(false);
  for (Node* next = FlatTreeNext(*this, this); next;) {
    bool skip_subtree = false;
    if (next->IsElementNode()) {
      Element* const element = static_cast<Element*>(next);
      if (const std::u16string* const value =
              element->FindAttribute(u"focusgroup")) {
        const std::u16string copied = *value;
        element->UpdateFocusgroup(&copied);
      }
      if (const ShadowRoot* const next_shadow_root = element->GetShadowRoot()) {
        skip_subtree = !next_shadow_root->HasFocusgroupAttributeOnDescendant();
      }
    }
    next = skip_subtree ? FlatTreeNextSkippingChildren(*next, this)
                        : FlatTreeNext(*next, this);
  }
}

}  // namespace mitto
