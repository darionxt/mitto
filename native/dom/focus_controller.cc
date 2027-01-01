// Copyright (C) 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nuanti Ltd.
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

#include "mitto/dom/focus_controller.h"

#include <algorithm>
#include <initializer_list>
#include <limits>
#include <optional>
#include <unordered_map>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/focusgroup.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_frame_owner_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/layout_tree_builder_traversal.h"
#include "mitto/dom/popover_data.h"
#include "mitto/dom/reading_flow.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/dom/window.h"
#include "mitto/layout/layout_object.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {
namespace {

// The document that `frame` shows, as Blink's LocalFrame::View() is there
// for one, or null, as for a frame that its element's removal detached: its
// window has lost it, though the frame itself stays until the task ends.
Document* DocumentOf(const Frame* frame) {
  Window* const window = frame ? frame->DomWindow() : nullptr;
  return window && window->GetFrame() == frame && window->HasDocument()
             ? &window->GetDocument()
             : nullptr;
}

// What Blink's DispatchEvent() of an Event::Create() at a window does: a
// trusted event that does not bubble and can't be canceled.
void DispatchWindowEvent(Window& window, const std::u16string& type) {
  Event* const event = Event::Create(type, bindings::EventInit());
  event->SetTrusted(true);
  window.DispatchEvent(event);
}

// DispatchFocusEvent() of focus_controller.cc: `focused_element` hears that
// it has the focus again, as the page got it back, while it keeps it.
void DispatchFocusEvent(const Document& document, Element& focused_element) {
  focused_element.DispatchFocusEvent(nullptr, FocusType::kPage, nullptr);
  if (&focused_element == document.FocusedElement()) {
    focused_element.DispatchFocusInEvent(u"focusin", nullptr, FocusType::kPage,
                                         nullptr);
    if (&focused_element == document.FocusedElement()) {
      focused_element.DispatchFocusInEvent(u"DOMFocusIn", nullptr,
                                           FocusType::kPage, nullptr);
    }
  }
}

// Sequential focus navigation, as Blink's FocusNavigation and
// ScopedFocusNavigation walk each scope: a document, a shadow tree, a slot's
// assigned nodes or its fallback content, an open popover after its invoker,
// and a `reading-flow` container and each of its items. Blink's scroll markers,
// carousels and ::column, whose scopes and order come with CSS pseudo-elements
// that a Page does not make, have no element here.

// The owner of the scope of each node that a walk met: Blink's OwnerMap.
using OwnerMap = std::unordered_map<const Node*, Element*>;

HTMLSlotElement* AsSlot(const Node* node) {
  if (!node || !node->IsElementNode() ||
      !static_cast<const Element*>(node)->HasHTMLTagName(u"slot")) {
    return nullptr;
  }
  return static_cast<HTMLSlotElement*>(const_cast<Node*>(node));
}

HTMLFrameOwnerElement* AsFrameOwner(Element* element) {
  if (element && (element->HasHTMLTagName(u"iframe") ||
                  element->HasHTMLTagName(u"frame") ||
                  element->HasHTMLTagName(u"object") ||
                  element->HasHTMLTagName(u"embed"))) {
    return static_cast<HTMLFrameOwnerElement*>(element);
  }
  return nullptr;
}

bool IsShadowHost(const Element* element) {
  return element && element->GetShadowRoot();
}

// Node::IsInTreeScope(): it is in a document's tree or a shadow tree.
bool IsInTreeScope(const Node& node) {
  const Node& root = node.TreeRoot();
  return root.IsDocumentNode() || root.IsShadowRoot();
}

// Element::GetIntegralAttribute() of tabindex: its integer, or `default_value`
// for none or one that is no integer.
int TabIndexOr(const Element& element, int default_value) {
  const std::u16string* const value = element.FindAttribute(u"tabindex");
  if (!value) {
    return default_value;
  }
  return ParseHTMLInteger(*value).value_or(default_value);
}

// Whether `node` is an item of a reading-flow container, which owns a scope of
// what it holds. A frame's element owns its document's scope instead.
bool IsReadingFlowItemScopeOwner(const Node* node) {
  if (!node || !node->IsElementNode() ||
      static_cast<const Element*>(node)->HasHTMLTagName(u"iframe")) {
    return false;
  }
  const Node* const layout_parent =
      layout_tree_builder_traversal::LayoutParent(*node);
  return layout_parent && IsReadingFlowContainer(*layout_parent);
}

// Whether `node` is a reading-flow container, an element in `display:
// contents` in one, or an item of one.
bool IsReadingFlowScopeOwner(const Node* node) {
  return ReadingFlowContainerOrDisplayContents(node) ||
         IsReadingFlowItemScopeOwner(node);
}

// FlatTreeTraversal::Contains().
bool FlatTreeContains(const Node& ancestor, const Node& node) {
  for (const Node* current = &node; current;
       current = current->FlatTreeParent()) {
    if (current == &ancestor) {
      return true;
    }
  }
  return false;
}

Element* InvokerForOpenPopover(const Node* node) {
  if (!node || !node->IsElementNode() ||
      !static_cast<const Element*>(node)->IsHTMLElement()) {
    return nullptr;
  }
  const auto* const popover = static_cast<const HTMLElement*>(node);
  if (!popover->PopoverOpen()) {
    return nullptr;
  }
  Element* const invoker = popover->GetPopoverData()->invoker();
  // A popover that holds its own invoker would loop (crbug.com/542274292).
  if (invoker && FlatTreeContains(*popover, *invoker)) {
    return nullptr;
  }
  return invoker;
}

// The popover is in the element's own tree: a host or a slot within a popover
// is the owner of a scope between the two.
const Element* InclusiveAncestorOpenPopoverWithInvoker(const Element* element) {
  const Node& root = element->TreeRoot();
  for (const Element* current = element; current;
       current = current->FlatTreeParentElement()) {
    if (&current->TreeRoot() != &root) {
      break;
    }
    if (InvokerForOpenPopover(current)) {
      return current;
    }
  }
  return nullptr;
}

// ElementTraversal's walks within `root`, which they never leave.
Element* NextElement(const Node& current, const Node& root) {
  for (Node* next = current.NextInTree(&root); next;
       next = next->NextInTree(&root)) {
    if (next->IsElementNode()) {
      return static_cast<Element*>(next);
    }
  }
  return nullptr;
}

// NodeTraversal::Previous(): null at `root`, which it may give itself.
Element* PreviousElement(const Node& current, const Node& root) {
  for (const Node* node = &current; node != &root;) {
    if (Node* const sibling = node->PreviousSibling()) {
      node = sibling;
      while (Node* const last = node->LastChild()) {
        node = last;
      }
    } else {
      node = node->ParentNode();
    }
    if (!node) {
      return nullptr;
    }
    if (node->IsElementNode()) {
      return static_cast<Element*>(const_cast<Node*>(node));
    }
  }
  return nullptr;
}

Element* LastElementWithin(const Node& root) {
  const Node* last = root.LastChild();
  if (!last) {
    return nullptr;
  }
  while (Node* const child = last->LastChild()) {
    last = child;
  }
  return last->IsElementNode() ? static_cast<Element*>(const_cast<Node*>(last))
                               : PreviousElement(*last, root);
}

// This class defines the navigation order.
class FocusNavigation final {
  STACK_ALLOCATED();

 public:
  static FocusNavigation Create(Node& scoping_root_node, OwnerMap& owner_map) {
    if (HTMLSlotElement* const slot = AsSlot(&scoping_root_node)) {
      if (slot->AssignedNodes().empty()) {
        return FocusNavigation(scoping_root_node, slot, owner_map);
      }
      // A slot with assigned nodes is in a shadow tree, and its scope is that
      // of its host's children.
      return FocusNavigation(*scoping_root_node.ContainingShadowRoot()->Host(),
                             slot, owner_map);
    }
    return FocusNavigation(scoping_root_node, nullptr, owner_map);
  }

  // In the order of the reading flow for its elements, and else of the tree.
  const Element* Next(const Element& current) {
    if (const auto it = reading_flow_next_elements_.find(&current);
        it != reading_flow_next_elements_.end()) {
      return it->second;
    }
    Element* next = NextElement(current, *root_);
    while (next && !IsOwnedByRoot(*next)) {
      next = NextElement(*next, *root_);
    }
    return next;
  }

  const Element* Previous(const Element& current) {
    if (const auto it = reading_flow_previous_elements_.find(&current);
        it != reading_flow_previous_elements_.end()) {
      return it->second;
    }
    Element* previous = PreviousElement(current, *root_);
    if (previous == root_) {
      return nullptr;
    }
    while (previous && !IsOwnedByRoot(*previous)) {
      previous = PreviousElement(*previous, *root_);
    }
    return previous;
  }

  const Element* First() {
    if (reading_flow_first_element_) {
      return reading_flow_first_element_;
    }
    if (root_->IsElementNode()) {
      Element* const root_element = static_cast<Element*>(root_);
      if (IsOwnedByRoot(*root_element)) {
        return root_element;
      }
    }
    Element* first = root_->FirstElementChild();
    while (first && !IsOwnedByRoot(*first)) {
      first = NextElement(*first, *root_);
    }
    return first;
  }

  const Element* Last() {
    if (reading_flow_last_element_) {
      return reading_flow_last_element_;
    }
    Element* last = LastElementWithin(*root_);
    while (last && !IsOwnedByRoot(*last)) {
      last = PreviousElement(*last, *root_);
    }
    return last;
  }

  Element* Owner() {
    if (slot_) {
      return slot_;
    }
    if (IsReadingFlowScopeOwner(root_)) {
      return static_cast<Element*>(root_);
    }
    return FindOwner(*root_);
  }

  Node* Root() const { return root_; }

  bool HasReadingFlowContainer() const { return has_reading_flow_container_; }

 private:
  FocusNavigation(Node& root, HTMLSlotElement* slot, OwnerMap& owner_map)
      : root_(&root), slot_(slot), owner_map_(&owner_map) {
    // A shadow tree's content is laid out in its host, and a slot's in the slot
    // or around it.
    const Node* container = slot;
    if (!container) {
      container =
          root.IsShadowRoot() ? static_cast<ShadowRoot&>(root).Host() : &root;
    }
    if (ReadingFlowContainerOrDisplayContents(container)) {
      SetReadingFlowInfo();
    }
  }

  void SetReadingFlowInfo() {
    has_reading_flow_container_ = true;
    Element* previous = nullptr;
    for (Element* const child : ReadingFlowChildren(*Owner())) {
      if (!IsOwnedByRoot(*child)) {
        continue;
      }
      if (previous) {
        reading_flow_next_elements_.emplace(previous, child);
      } else {
        reading_flow_first_element_ = child;
      }
      reading_flow_previous_elements_.emplace(child, previous);
      previous = child;
    }
    if (previous) {
      reading_flow_next_elements_.emplace(previous, nullptr);
      reading_flow_last_element_ = previous;
    }
  }

  Element* TreeOwner(Node* node) {
    if (node->IsShadowRoot()) {
      return static_cast<ShadowRoot*>(node)->Host();
    }
    if (Frame* const frame = node->GetDocument().GetFrame()) {
      return frame->Owner();
    }
    return nullptr;
  }

  // The owner of a node's scope: the slot that takes it, or that holds it as
  // fallback content; the reading-flow container or item that it is in; the
  // host of its shadow tree; the element of its document's frame; or the
  // invoker of the open popover that it is in.
  Element* FindOwner(Node& node) {
    if (const auto it = owner_map_->find(&node); it != owner_map_->end()) {
      return it->second;
    }
    // Fallback content's owner is the nearest slot around it, even one that
    // has assigned nodes.
    Element* owner = nullptr;
    Element* owner_slot_or_container = nullptr;
    if (node.IsElementNode()) {
      owner_slot_or_container =
          FocusController::FindScopeOwnerSlotOrReadingFlowContainer(
              static_cast<Element&>(node));
    }
    if (owner_slot_or_container) {
      owner = owner_slot_or_container;
    } else if (AsSlot(node.ParentNode())) {
      owner = node.ParentOrShadowHostElement();
    } else if (&node == &node.TreeRoot()) {
      owner = TreeOwner(&node);
    } else if (Element* const invoker = InvokerForOpenPopover(&node)) {
      owner = invoker;
    } else if (node.ParentNode()) {
      owner = FindOwner(*node.ParentNode());
    }
    owner_map_->emplace(&node, owner);
    return owner;
  }

  bool IsOwnedByRoot(Node& node) { return FindOwner(node) == Owner(); }

  Node* root_;
  HTMLSlotElement* slot_;
  OwnerMap* owner_map_;
  // Whether a reading-flow container orders the scope, and then its first and
  // last elements, and the one after and before each, null at the ends.
  bool has_reading_flow_container_ = false;
  Element* reading_flow_first_element_ = nullptr;
  Element* reading_flow_last_element_ = nullptr;
  CPPGC_PLUGIN_IGNORE("The flat tree holds them, as no script runs here.")
  std::unordered_map<const Element*, Element*> reading_flow_next_elements_;
  CPPGC_PLUGIN_IGNORE("The flat tree holds them, as no script runs here.")
  std::unordered_map<const Element*, Element*> reading_flow_previous_elements_;
};

class ScopedFocusNavigation {
  STACK_ALLOCATED();

 public:
  // The element after or before the current one in the scope, in the HTML
  // Standard's order: those with a positive tabindex first, lowest first,
  // then those of tabindex 0 in tree order, with a shadow tree's order in
  // place of its host.
  Element* FindFocusableElement(FocusType type) {
    return type == FocusType::kForward ? NextFocusableElement()
                                       : PreviousFocusableElement();
  }

  Element* CurrentElement() const { return const_cast<Element*>(current_); }
  Element* Owner() {
    Element* const owner = navigation_.Owner();
    // An open popover that is a reading-flow container or item owns its scope,
    // but the way out is to its invoker.
    if (Element* const invoker = InvokerForOpenPopover(owner);
        invoker && IsReadingFlowScopeOwner(owner)) {
      return invoker;
    }
    return owner;
  }
  Node* Root() const { return navigation_.Root(); }

  static ScopedFocusNavigation CreateFor(const Element& current,
                                         OwnerMap& owner_map);
  static ScopedFocusNavigation CreateForDocument(Document& document,
                                                 OwnerMap& owner_map) {
    return ScopedFocusNavigation(document, nullptr, owner_map);
  }
  static ScopedFocusNavigation OwnedByNonFocusableFocusScopeOwner(
      Element& element,
      OwnerMap& owner_map);
  static ScopedFocusNavigation OwnedByShadowHost(const Element& element,
                                                 OwnerMap& owner_map) {
    return ScopedFocusNavigation(*element.GetShadowRoot(), nullptr, owner_map);
  }
  static ScopedFocusNavigation OwnedByIFrame(const HTMLFrameOwnerElement& owner,
                                             OwnerMap& owner_map) {
    return ScopedFocusNavigation(*DocumentOf(owner.ContentFrame()), nullptr,
                                 owner_map);
  }
  static ScopedFocusNavigation OwnedByPopoverInvoker(const Element& invoker,
                                                     OwnerMap& owner_map) {
    HTMLElement* const popover = invoker.GetOpenPopoverTarget();
    if (IsShadowHost(popover)) {
      return OwnedByShadowHost(*popover, owner_map);
    }
    return ScopedFocusNavigation(*popover, nullptr, owner_map);
  }
  static ScopedFocusNavigation OwnedByReadingFlow(const Element& owner,
                                                  OwnerMap& owner_map) {
    DCHECK(IsReadingFlowScopeOwner(&owner));
    return ScopedFocusNavigation(const_cast<Element&>(owner), nullptr,
                                 owner_map);
  }
  static ScopedFocusNavigation OwnedByHTMLSlotElement(HTMLSlotElement& slot,
                                                      OwnerMap& owner_map) {
    return ScopedFocusNavigation(slot, nullptr, owner_map);
  }
  static HTMLSlotElement* FindFallbackScopeOwnerSlot(const Element& element) {
    for (Element* parent = element.ParentElement(); parent;
         parent = parent->ParentElement()) {
      if (HTMLSlotElement* const slot = AsSlot(parent)) {
        return slot->AssignedNodes().empty() ? slot : nullptr;
      }
    }
    return nullptr;
  }

 private:
  ScopedFocusNavigation(Node& scoping_root_node,
                        const Element* current,
                        OwnerMap& owner_map)
      : current_(current),
        navigation_(FocusNavigation::Create(scoping_root_node, owner_map)) {}

  Element* FindElementWithExactTabIndex(int tab_index, FocusType type);
  Element* NextElementWithGreaterTabIndex(int tab_index);
  Element* PreviousElementWithLowerTabIndex(int tab_index);
  // The tabindex that orders `element` in the scope: a positive one counts as 0
  // among what a reading-flow container orders.
  int ReadingFlowAdjustedTabIndex(const Element& element) const {
    const int tab_index = FocusController::AdjustedTabIndex(element);
    return navigation_.HasReadingFlowContainer() ? std::min(0, tab_index)
                                                 : tab_index;
  }
  Element* NextFocusableElement();
  Element* PreviousFocusableElement();

  // Whether the element is an item of a focusgroup's segment other than the
  // segment's entry, which sequential navigation skips.
  bool IsNonEntryFocusgroupItem(const Element& element);
  // The same, but for a shadow host, a slot, and a reading-flow container or
  // item, whose scope may hold the entry.
  bool ShouldSkipForFocusgroup(const Element& element);

  void SetCurrentElement(const Element* element) { current_ = element; }
  void MoveToNext() { SetCurrentElement(navigation_.Next(*CurrentElement())); }
  void MoveToPrevious() {
    SetCurrentElement(navigation_.Previous(*CurrentElement()));
  }
  void MoveToFirst() { SetCurrentElement(navigation_.First()); }
  void MoveToLast() { SetCurrentElement(navigation_.Last()); }

  const Element* current_;
  FocusNavigation navigation_;
  // The entry of each focusgroup segment, by the segment's first item, for
  // one walk.
  CPPGC_PLUGIN_IGNORE("The flat tree holds them, as no script runs here.")
  std::unordered_map<const Element*, const Element*>
      focusgroup_segment_entry_cache_;
  // The root of the directional key handler of the focused element, once
  // read: unset, or null for none.
  std::optional<const Element*> focused_directional_key_handler_root_;
};

bool ScopedFocusNavigation::IsNonEntryFocusgroupItem(const Element& element) {
  if (!focused_directional_key_handler_root_.has_value()) {
    focused_directional_key_handler_root_ =
        focusgroup::GetDirectionalKeyHandlerRootForFocusedElement(
            element.GetDocument());
  }
  const Element* const focused_directional_key_handler_root =
      *focused_directional_key_handler_root_;

  // In a subtree that focusgroup="none" or the top layer excludes, the Tab
  // order is the normal one.
  if (focusgroup::FindExcludedSubtreeRoot(&element)) {
    return false;
  }
  const Element* const focusgroup_owner =
      focusgroup::GetFocusgroupOwnerOfItem(&element);
  if (!focusgroup_owner) {
    return false;
  }
  // An item that the keyboard can't reach, such as a popover invoker with a
  // negative tabindex, is in no segment.
  const Element* const segment_first_item = focusgroup::FocusgroupItemInSegment(
      element, focusgroup::ItemPosition::kFirst);
  if (!segment_first_item) {
    return false;
  }
  const Element* segment_entry = nullptr;
  if (const auto it = focusgroup_segment_entry_cache_.find(segment_first_item);
      it != focusgroup_segment_entry_cache_.end()) {
    segment_entry = it->second;
  } else {
    segment_entry = focusgroup::GetEntryElementForFocusgroupSegmentFromFirst(
        *segment_first_item, *focusgroup_owner);
    CHECK(segment_entry);
    focusgroup_segment_entry_cache_.emplace(segment_first_item, segment_entry);
  }
  // With the focus on, or in, a directional key handler of the same
  // focusgroup, Tab lands on this item rather than on the segment's entry.
  if (segment_entry != &element && focused_directional_key_handler_root &&
      focused_directional_key_handler_root != &element &&
      focusgroup::GetFocusgroupOwnerOfItem(
          focused_directional_key_handler_root) == focusgroup_owner) {
    return false;
  }
  return segment_entry != &element;
}

bool ScopedFocusNavigation::ShouldSkipForFocusgroup(const Element& element) {
  if (!IsNonEntryFocusgroupItem(element)) {
    return false;
  }
  // Such an owner of a scope that is a non-entry item lets the walk into its
  // scope, which may hold the entry.
  return !element.AuthorShadowRoot() && !AsSlot(&element) &&
         !IsReadingFlowScopeOwner(&element);
}

ScopedFocusNavigation ScopedFocusNavigation::CreateFor(const Element& current,
                                                       OwnerMap& owner_map) {
  if (Element* const owner =
          FocusController::FindScopeOwnerSlotOrReadingFlowContainer(current)) {
    return ScopedFocusNavigation(*owner, &current, owner_map);
  }
  if (HTMLSlotElement* const slot = FindFallbackScopeOwnerSlot(current)) {
    return ScopedFocusNavigation(*slot, &current, owner_map);
  }
  if (const Element* const popover =
          InclusiveAncestorOpenPopoverWithInvoker(&current)) {
    return ScopedFocusNavigation(const_cast<Element&>(*popover), &current,
                                 owner_map);
  }
  DCHECK(IsInTreeScope(current));
  return ScopedFocusNavigation(current.TreeRoot(), &current, owner_map);
}

// HTMLElement::HasCustomFocusLogic(), which keeps the walk out of the user
// agent's shadow tree. A plugin has it too, but no shadow tree here, and an
// input for dates and times has not, whose fields are no nodes here either.
bool HasCustomFocusLogic(const Element& element) {
  return element.HasHTMLTagName(u"input") ||
         element.HasHTMLTagName(u"textarea");
}

bool IsShadowHostWithoutCustomFocusLogic(const Element& element) {
  return IsShadowHost(&element) && !HasCustomFocusLogic(element);
}

bool IsNonKeyboardFocusableShadowHost(const Element& element) {
  if (!IsShadowHostWithoutCustomFocusLogic(element) ||
      element.IsShadowHostWithDelegatesFocus()) {
    return false;
  }
  if (!element.IsFocusable()) {
    return true;
  }
  if (element.IsKeyboardFocusable()) {
    return false;
  }
  // A host that can have the focus but not by the keyboard, as with a
  // negative tabindex or as a scroller with focusable children. A negative
  // tabindex keeps the walk out, but in a focusgroup, whose items inside the
  // host stay reachable by Tab.
  if (TabIndexOr(element, 0) < 0) {
    return focusgroup::FindFocusgroupOwner(&element);
  }
  return true;
}

bool IsNonKeyboardFocusablePopoverInvoker(const Element& element) {
  return element.GetOpenPopoverTarget() && !element.IsKeyboardFocusable();
}

bool IsNonKeyboardFocusableReadingFlowOwner(const Element& element) {
  return IsReadingFlowScopeOwner(&element) && !element.IsKeyboardFocusable();
}

bool IsKeyboardFocusableReadingFlowOwner(const Element& element) {
  return IsReadingFlowScopeOwner(&element) && element.IsKeyboardFocusable();
}

bool IsKeyboardFocusableShadowHost(const Element& element) {
  return IsShadowHostWithoutCustomFocusLogic(element) &&
         (element.IsKeyboardFocusable() ||
          element.IsShadowHostWithDelegatesFocus());
}

bool IsKeyboardFocusablePopoverInvoker(const Element& element) {
  return element.GetOpenPopoverTarget() && element.IsKeyboardFocusable();
}

bool IsNonFocusableFocusScopeOwner(const Element& element) {
  return IsNonKeyboardFocusableShadowHost(element) || AsSlot(&element) ||
         IsNonKeyboardFocusableReadingFlowOwner(element) ||
         IsNonKeyboardFocusablePopoverInvoker(element);
}

bool ShouldVisit(const Element& element) {
  // An open popover with an invoker is visited as a scope after its invoker,
  // not where it is in the tree.
  if (InvokerForOpenPopover(&element) && !element.IsKeyboardFocusable()) {
    return false;
  }
  return element.IsKeyboardFocusable() ||
         element.IsShadowHostWithDelegatesFocus() ||
         IsNonFocusableFocusScopeOwner(element);
}

Element* ScopedFocusNavigation::FindElementWithExactTabIndex(int tab_index,
                                                             FocusType type) {
  // The search takes in the current element.
  for (; CurrentElement();
       type == FocusType::kForward ? MoveToNext() : MoveToPrevious()) {
    Element* const current = CurrentElement();
    if (ShouldVisit(*current) &&
        ReadingFlowAdjustedTabIndex(*current) == tab_index &&
        !ShouldSkipForFocusgroup(*current)) {
      return current;
    }
  }
  return nullptr;
}

Element* ScopedFocusNavigation::NextElementWithGreaterTabIndex(int tab_index) {
  // The search takes in the current element.
  int winning_tab_index = std::numeric_limits<int>::max();
  Element* winner = nullptr;
  for (; CurrentElement(); MoveToNext()) {
    Element* const current = CurrentElement();
    const int current_tab_index = ReadingFlowAdjustedTabIndex(*current);
    if (ShouldVisit(*current) && current_tab_index > tab_index &&
        !ShouldSkipForFocusgroup(*current)) {
      if (!winner || current_tab_index < winning_tab_index) {
        winner = current;
        winning_tab_index = current_tab_index;
      }
    }
  }
  SetCurrentElement(winner);
  return winner;
}

Element* ScopedFocusNavigation::PreviousElementWithLowerTabIndex(
    int tab_index) {
  // The search takes in the current element.
  int winning_tab_index = 0;
  Element* winner = nullptr;
  for (; CurrentElement(); MoveToPrevious()) {
    Element* const current = CurrentElement();
    const int current_tab_index = ReadingFlowAdjustedTabIndex(*current);
    if (ShouldVisit(*current) && current_tab_index < tab_index &&
        current_tab_index > winning_tab_index &&
        !ShouldSkipForFocusgroup(*current)) {
      winner = current;
      winning_tab_index = current_tab_index;
    }
  }
  SetCurrentElement(winner);
  return winner;
}

Element* ScopedFocusNavigation::NextFocusableElement() {
  Element* const current = CurrentElement();
  if (current) {
    const int tab_index = ReadingFlowAdjustedTabIndex(*current);
    // After an element out of the tabbing cycle comes the next in tree
    // order.
    if (tab_index < 0) {
      for (MoveToNext(); CurrentElement(); MoveToNext()) {
        Element* const next = CurrentElement();
        if (ShouldVisit(*next) && ReadingFlowAdjustedTabIndex(*next) >= 0 &&
            !ShouldSkipForFocusgroup(*next)) {
          return next;
        }
      }
      // Nothing after it in the scope: the caller goes on after the scope's
      // owner, where falling through would start the scope again.
      return nullptr;
    }
    // One of the same tabindex after it in the scope.
    MoveToNext();
    if (Element* const winner =
            FindElementWithExactTabIndex(tab_index, FocusType::kForward)) {
      return winner;
    }
    // The last of tabindex 0 ends the tabbing order.
    if (!tab_index) {
      return nullptr;
    }
  }
  // The first in the scope of the lowest tabindex above the current one's,
  // or above 0 for none.
  MoveToFirst();
  if (Element* const winner = NextElementWithGreaterTabIndex(
          current ? ReadingFlowAdjustedTabIndex(*current) : 0)) {
    return winner;
  }
  // None above it: the first of tabindex 0.
  MoveToFirst();
  return FindElementWithExactTabIndex(0, FocusType::kForward);
}

Element* ScopedFocusNavigation::PreviousFocusableElement() {
  // The last before the current one of the same tabindex, or for none the
  // last of tabindex 0.
  int tab_index;
  Element* const current = CurrentElement();
  if (current) {
    MoveToPrevious();
    tab_index = ReadingFlowAdjustedTabIndex(*current);
  } else {
    MoveToLast();
    tab_index = 0;
  }
  // Before an element out of the tabbing cycle comes the previous one in
  // tree order.
  if (tab_index < 0) {
    for (; CurrentElement(); MoveToPrevious()) {
      Element* const previous = CurrentElement();
      if (ShouldVisit(*previous) &&
          ReadingFlowAdjustedTabIndex(*previous) >= 0 &&
          !ShouldSkipForFocusgroup(*previous)) {
        return previous;
      }
    }
    return nullptr;
  }
  if (Element* const winner =
          FindElementWithExactTabIndex(tab_index, FocusType::kBackward)) {
    return winner;
  }
  // The last in the scope of the highest positive tabindex below the
  // current one's.
  tab_index =
      (current && tab_index) ? tab_index : std::numeric_limits<int>::max();
  MoveToLast();
  return PreviousElementWithLowerTabIndex(tab_index);
}

Element* FindFocusableElementRecursivelyForward(ScopedFocusNavigation& scope,
                                                OwnerMap& owner_map) {
  // The search leaves out the starting element.
  while (Element* const found =
             scope.FindFocusableElement(FocusType::kForward)) {
    if (found->IsShadowHostWithDelegatesFocus()) {
      // With a tabindex that is not negative, or none, the search goes into
      // its shadow tree.
      if (FocusController::AdjustedTabIndex(*found) >= 0 &&
          IsShadowHostWithoutCustomFocusLogic(*found)) {
        ScopedFocusNavigation inner_scope =
            ScopedFocusNavigation::OwnedByShadowHost(*found, owner_map);
        if (Element* const inner = FindFocusableElementRecursivelyForward(
                inner_scope, owner_map)) {
          return inner;
        }
      }
      continue;
    }
    if (!IsNonFocusableFocusScopeOwner(*found)) {
      if (found->AuthorShadowRoot()) {
        // A keyboard focusable host that is a non-entry focusgroup item: the
        // entry may be inside it, else the search goes on past it.
        Element* const focusgroup_owner =
            focusgroup::GetFocusgroupOwnerOfItem(found);
        if (focusgroup_owner && !focusgroup::IsEntryElementForFocusgroupSegment(
                                    *found, *focusgroup_owner)) {
          ScopedFocusNavigation inner_scope =
              ScopedFocusNavigation::OwnedByShadowHost(*found, owner_map);
          if (Element* const inner = FindFocusableElementRecursivelyForward(
                  inner_scope, owner_map)) {
            return inner;
          }
          continue;
        }
      }
      return found;
    }
    // A host or a slot that can't have the focus: the search goes into its
    // scope, and on in this one if that has nothing.
    ScopedFocusNavigation inner_scope =
        ScopedFocusNavigation::OwnedByNonFocusableFocusScopeOwner(*found,
                                                                  owner_map);
    if (Element* const inner =
            FindFocusableElementRecursivelyForward(inner_scope, owner_map)) {
      return inner;
    }
  }
  return nullptr;
}

Element* FindFocusableElementRecursivelyBackward(ScopedFocusNavigation& scope,
                                                 OwnerMap& owner_map) {
  // The search leaves out the starting element.
  while (Element* const found =
             scope.FindFocusableElement(FocusType::kBackward)) {
    // A keyboard focusable host: what is inside it, else the host.
    if (IsKeyboardFocusableShadowHost(*found)) {
      ScopedFocusNavigation inner_scope =
          ScopedFocusNavigation::OwnedByShadowHost(*found, owner_map);
      if (Element* const inner =
              FindFocusableElementRecursivelyBackward(inner_scope, owner_map)) {
        return inner;
      }
      if (found->IsShadowHostWithDelegatesFocus()) {
        continue;
      }
      // A host that is a non-entry focusgroup item, with nothing inside, is
      // no tab stop.
      if (found->AuthorShadowRoot()) {
        Element* const focusgroup_owner =
            focusgroup::GetFocusgroupOwnerOfItem(found);
        if (focusgroup_owner && !focusgroup::IsEntryElementForFocusgroupSegment(
                                    *found, *focusgroup_owner)) {
          continue;
        }
      }
      return found;
    }
    // A reading-flow container or item that the keyboard can reach: the same.
    if (IsKeyboardFocusableReadingFlowOwner(*found)) {
      ScopedFocusNavigation inner_scope =
          ScopedFocusNavigation::OwnedByReadingFlow(*found, owner_map);
      Element* const inner =
          FindFocusableElementRecursivelyBackward(inner_scope, owner_map);
      return inner ? inner : found;
    }
    // A host that delegates the focus with a negative tabindex keeps its
    // whole shadow tree out.
    if (found->IsShadowHostWithDelegatesFocus() &&
        FocusController::AdjustedTabIndex(*found) < 0) {
      continue;
    }
    // A host or a slot that can't have the focus: what is inside its scope,
    // else on in this one.
    if (IsNonFocusableFocusScopeOwner(*found)) {
      ScopedFocusNavigation inner_scope =
          ScopedFocusNavigation::OwnedByNonFocusableFocusScopeOwner(*found,
                                                                    owner_map);
      if (Element* const inner =
              FindFocusableElementRecursivelyBackward(inner_scope, owner_map)) {
        return inner;
      }
      continue;
    }
    if (!found->IsShadowHostWithDelegatesFocus()) {
      return found;
    }
  }
  return nullptr;
}

Element* FindFocusableElementRecursively(FocusType type,
                                         ScopedFocusNavigation& scope,
                                         OwnerMap& owner_map) {
  return type == FocusType::kForward
             ? FindFocusableElementRecursivelyForward(scope, owner_map)
             : FindFocusableElementRecursivelyBackward(scope, owner_map);
}

// Into the documents of the frames that a found element holds, down to a
// focusable element or the deepest frame's element.
Element* FindFocusableElementDescendingDownIntoFrameDocument(
    FocusType type,
    Element* element,
    OwnerMap& owner_map) {
  while (HTMLFrameOwnerElement* const owner = AsFrameOwner(element)) {
    Document* const document = DocumentOf(owner->ContentFrame());
    if (!document) {
      break;
    }
    document->UpdateStyleAndLayout();
    ScopedFocusNavigation scope =
        ScopedFocusNavigation::OwnedByIFrame(*owner, owner_map);
    Element* const found =
        FindFocusableElementRecursively(type, scope, owner_map);
    if (!found) {
      break;
    }
    DCHECK_NE(element, found);
    element = found;
  }
  return element;
}

ScopedFocusNavigation GetScopeFor(Element*& owner, OwnerMap& owner_map) {
  ScopedFocusNavigation new_scope =
      ScopedFocusNavigation::CreateFor(*owner, owner_map);
  // An element that is both the root of a scope and its owner, as
  // <slot popover>, goes up (crbug.com/447888734).
  while (new_scope.Owner() == owner) {
    owner = owner->ParentElement();
    if (!owner) {
      break;
    }
    new_scope = ScopedFocusNavigation::CreateFor(*owner, owner_map);
  }
  return new_scope;
}

Element* FindFocusableElementAcrossFocusScopesForward(
    ScopedFocusNavigation& scope,
    OwnerMap& owner_map) {
  const Element* const current = scope.CurrentElement();
  Element* found = nullptr;
  if (current) {
    if (IsShadowHostWithoutCustomFocusLogic(*current)) {
      ScopedFocusNavigation inner_scope =
          ScopedFocusNavigation::OwnedByShadowHost(*current, owner_map);
      found = FindFocusableElementRecursivelyForward(inner_scope, owner_map);
    } else if (current->GetOpenPopoverTarget()) {
      ScopedFocusNavigation inner_scope =
          ScopedFocusNavigation::OwnedByPopoverInvoker(*current, owner_map);
      found = FindFocusableElementRecursivelyForward(inner_scope, owner_map);
    } else if (IsReadingFlowScopeOwner(current)) {
      ScopedFocusNavigation inner_scope =
          ScopedFocusNavigation::OwnedByReadingFlow(*current, owner_map);
      found = FindFocusableElementRecursivelyForward(inner_scope, owner_map);
    }
  }
  if (!found) {
    found = FindFocusableElementRecursivelyForward(scope, owner_map);
  }
  // Up the scopes until one has an element to go to.
  ScopedFocusNavigation current_scope = scope;
  while (!found) {
    Element* owner = current_scope.Owner();
    if (!owner) {
      break;
    }
    if (HTMLElement* const popover = owner->GetOpenPopoverTarget();
        popover && popover != current_scope.Root()) {
      ScopedFocusNavigation inner_scope =
          ScopedFocusNavigation::OwnedByPopoverInvoker(*owner, owner_map);
      found = FindFocusableElementRecursivelyForward(inner_scope, owner_map);
    }
    if (!found) {
      current_scope = GetScopeFor(owner, owner_map);
      found = FindFocusableElementRecursivelyForward(current_scope, owner_map);
    }
  }
  return FindFocusableElementDescendingDownIntoFrameDocument(
      FocusType::kForward, found, owner_map);
}

Element* FindFocusableElementAcrossFocusScopesBackward(
    ScopedFocusNavigation& scope,
    OwnerMap& owner_map) {
  Element* found = FindFocusableElementRecursivelyBackward(scope, owner_map);
  // An invoker found going back gives the last of its popover, else itself.
  while (found && found->GetOpenPopoverTarget()) {
    ScopedFocusNavigation inner_scope =
        ScopedFocusNavigation::OwnedByPopoverInvoker(*found, owner_map);
    Element* const inner =
        FindFocusableElementRecursivelyBackward(inner_scope, owner_map);
    if (!inner) {
      break;
    }
    found = inner;
  }
  // Up the scopes until one has an element to go to.
  ScopedFocusNavigation current_scope = scope;
  while (!found) {
    Element* owner = current_scope.Owner();
    if (!owner) {
      break;
    }
    if ((IsKeyboardFocusableShadowHost(*owner) &&
         !owner->IsShadowHostWithDelegatesFocus()) ||
        IsKeyboardFocusablePopoverInvoker(*owner) ||
        IsKeyboardFocusableReadingFlowOwner(*owner)) {
      // Back from the scope to its owner, unless the owner is a non-entry
      // focusgroup item: then on from the owner's scope.
      if (focusgroup::IsNonEntryFocusgroupScopeOwner(*owner)) {
        current_scope = GetScopeFor(owner, owner_map);
        found =
            FindFocusableElementRecursivelyBackward(current_scope, owner_map);
        continue;
      }
      found = owner;
      break;
    }
    current_scope = GetScopeFor(owner, owner_map);
    found = FindFocusableElementRecursivelyBackward(current_scope, owner_map);
  }
  return FindFocusableElementDescendingDownIntoFrameDocument(
      FocusType::kBackward, found, owner_map);
}

Element* FindFocusableElementAcrossFocusScopes(FocusType type,
                                               ScopedFocusNavigation& scope,
                                               OwnerMap& owner_map) {
  return type == FocusType::kForward
             ? FindFocusableElementAcrossFocusScopesForward(scope, owner_map)
             : FindFocusableElementAcrossFocusScopesBackward(scope, owner_map);
}

ScopedFocusNavigation ScopedFocusNavigation::OwnedByNonFocusableFocusScopeOwner(
    Element& element,
    OwnerMap& owner_map) {
  if (IsShadowHost(&element)) {
    return OwnedByShadowHost(element, owner_map);
  }
  if (IsReadingFlowScopeOwner(&element)) {
    return OwnedByReadingFlow(element, owner_map);
  }
  if (HTMLSlotElement* const slot = AsSlot(&element)) {
    return OwnedByHTMLSlotElement(*slot, owner_map);
  }
  CHECK(element.GetOpenPopoverTarget());
  return OwnedByPopoverInvoker(element, owner_map);
}

}  // namespace

FocusController::FocusController(Frame& top)
    : top_(top), focused_frame_(top.GetWeakPtr()) {}

FocusController::~FocusController() = default;

Frame* FocusController::FocusedFrame() const {
  return focused_frame_.get();
}

Frame& FocusController::FocusedOrMainFrame() const {
  if (Frame* const frame = FocusedFrame()) {
    return *frame;
  }
  return *top_;
}

void FocusController::SetFocusedFrame(Frame* frame) {
  if (focused_frame_.get() == frame || (is_changing_focused_frame_ && frame)) {
    return;
  }
  is_changing_focused_frame_ = true;
  // FocusResetEvent, and the fenced frames that Blink's first steps are for,
  // are not in Chrome 157.
  const base::WeakPtr<Frame> old_frame = focused_frame_;
  focused_frame_ = frame ? frame->GetWeakPtr() : base::WeakPtr<Frame>();
  const base::WeakPtr<Frame> new_frame = focused_frame_;
  // FrameSelection::FocusedOrActiveStateChanged(): the focused element of each
  // document stays the same, but matches :focus only while its frame has the
  // focus.
  for (const Frame* const changed : {old_frame.get(), new_frame.get()}) {
    if (Document* const document = DocumentOf(changed)) {
      if (Element* const focused_element = document->FocusedElement()) {
        focused_element->FocusStateChanged();
      }
    }
  }
  if (DocumentOf(old_frame.get())) {
    DispatchWindowEvent(*old_frame->DomWindow(), u"blur");
  }
  // The window of `frame` hears of it even if that event's listeners have
  // moved the focus again, as in Blink, but not once they took it away.
  if (DocumentOf(new_frame.get()) && IsFocused()) {
    DispatchWindowEvent(*new_frame->DomWindow(), u"focus");
  }
  is_changing_focused_frame_ = false;
}

void FocusController::RestoreFocusedFrame(Frame* frame) {
  focused_frame_ = frame ? frame->GetWeakPtr() : base::WeakPtr<Frame>();
}

void FocusController::FocusDocumentView(Frame* frame) {
  if (focused_frame_.get() == frame) {
    return;
  }
  if (Document* const document = DocumentOf(focused_frame_.get())) {
    if (document->FocusedElement()) {
      document->ClearFocusedElement();
    }
  }
  const base::WeakPtr<Frame> new_focused_frame =
      frame ? frame->GetWeakPtr() : base::WeakPtr<Frame>();
  if (Document* const document = DocumentOf(frame)) {
    if (Element* const focused_element = document->FocusedElement()) {
      DispatchFocusEvent(*document, *focused_element);
    }
  }
  // The blur and focus listeners may have taken the frame away, or its
  // document.
  if (frame && (!new_focused_frame || !DocumentOf(frame))) {
    return;
  }
  SetFocusedFrame(frame);
}

bool FocusController::IsDocumentFocused(const Document& document) const {
  if (!IsActive() || !focused_frame_ || !IsFocused()) {
    return false;
  }
  const Window* const window = document.DefaultView();
  const Frame* const frame = window ? window->GetFrame() : nullptr;
  return frame && focused_frame_->IsDescendantOf(*frame);
}

bool FocusController::FrameIsFocused(const Frame& frame) const {
  return focused_frame_.get() == &frame && IsFocused() && IsActive();
}

bool FocusController::SetFocusedElement(Element* element,
                                        Frame* new_focused_frame) {
  return SetFocusedElement(
      element, new_focused_frame,
      FocusParams(SelectionBehaviorOnFocus::kNone, FocusType::kNone));
}

bool FocusController::SetFocusedElement(Element* element,
                                        Frame* new_focused_frame,
                                        const FocusParams& params) {
  Document* const old_document = DocumentOf(FocusedFrame());
  Element* const old_focused_element =
      old_document ? old_document->FocusedElement() : nullptr;
  if (element && old_focused_element == element) {
    return true;
  }
  // RelinquishesEditingFocus() holds for every element of a document of a
  // frame, which is the only kind whose element has the focus.
  Document* new_document = nullptr;
  if (element) {
    new_document = &element->GetDocument();
  } else {
    new_document = DocumentOf(new_focused_frame);
  }
  if (new_document && old_document == new_document &&
      new_document->FocusedElement() == element) {
    return true;
  }
  const base::WeakPtr<Frame> held_frame = new_focused_frame
                                              ? new_focused_frame->GetWeakPtr()
                                              : base::WeakPtr<Frame>();
  if (old_document && old_document != new_document) {
    old_document->ClearFocusedElement();
  }
  // A blur listener may have taken the frame away.
  if (new_focused_frame && !DocumentOf(held_frame.get())) {
    SetFocusedFrame(nullptr);
    return false;
  }
  SetFocusedFrame(new_focused_frame);
  if (new_document) {
    return new_document->SetFocusedElement(element, params);
  }
  return true;
}

void FocusController::FrameDetached(const Frame& detached_frame) {
  if (&detached_frame == focused_frame_.get()) {
    SetFocusedFrame(nullptr);
  }
}

HTMLFrameOwnerElement* FocusController::FocusedFrameOwnerElement(
    const Frame& current_frame) const {
  for (Frame* frame = focused_frame_.get(); frame; frame = frame->Parent()) {
    if (frame->Parent() == &current_frame) {
      return frame->Owner();
    }
  }
  return nullptr;
}

// static
Element* FocusController::FindFocusableElementForTesting(FocusType type,
                                                         Element& element) {
  CHECK(type == FocusType::kForward || type == FocusType::kBackward);
  element.GetDocument().UpdateStyleAndLayout();
  CPPGC_PLUGIN_IGNORE("The flat tree holds them, as no script runs here.")
  OwnerMap owner_map;
  ScopedFocusNavigation scope =
      ScopedFocusNavigation::CreateFor(element, owner_map);
  return FindFocusableElementAcrossFocusScopes(type, scope, owner_map);
}

// static
int FocusController::AdjustedTabIndex(const Element& element) {
  if (IsNonKeyboardFocusableShadowHost(element) ||
      IsNonKeyboardFocusablePopoverInvoker(element)) {
    return 0;
  }
  // Not Element::TabIndex(), which gives -1 for none or one that is no
  // integer.
  if (element.IsShadowHostWithDelegatesFocus() || AsSlot(&element) ||
      IsReadingFlowScopeOwner(&element)) {
    return TabIndexOr(element, 0);
  }
  return TabIndexOr(element, element.IsFocusable() ? 0 : -1);
}

// static
Element* FocusController::FindScopeOwnerSlotOrReadingFlowContainer(
    const Element& current) {
  // Blink gives such a container or item only if it is an HTML element.
  const auto html_element = [](Element* owner) {
    return owner->IsHTMLElement() ? owner : nullptr;
  };
  const Element* element = &current;
  while (element) {
    if (HTMLSlotElement* const slot = slot_assignment::FindSlot(*element)) {
      const LayoutObject* const box = slot->GetLayoutObject();
      if (box && box->IsBox()) {
        return slot;
      }
      // With no box, the slot leaves what it takes to a reading-flow container
      // or item around it.
      Element* const parent = slot->FlatTreeParentElement();
      return parent && IsReadingFlowScopeOwner(parent) ? html_element(parent)
                                                       : slot;
    }
    Element* const parent = element->ParentElement();
    if (parent && IsReadingFlowScopeOwner(parent)) {
      return html_element(parent);
    }
    element = parent;
  }
  return nullptr;
}

void FocusController::SetInitialFocus(FocusType type) {
  AdvanceFocus(type, /*initial_focus=*/true);
}

bool FocusController::AdvanceFocus(
    FocusType type,
    bool initial_focus,
    InputDeviceCapabilities* source_capabilities) {
  CHECK(type == FocusType::kForward || type == FocusType::kBackward);
  return AdvanceFocusInDocumentOrder(&FocusedOrMainFrame(), nullptr, type,
                                     initial_focus, source_capabilities);
}

bool FocusController::AdvanceFocusInDocumentOrder(
    Frame* frame,
    Element* start,
    FocusType type,
    bool initial_focus,
    InputDeviceCapabilities* source_capabilities) {
  Document* const document = DocumentOf(frame);
  if (!document) {
    return false;
  }
  CPPGC_PLUGIN_IGNORE("The flat tree holds them, as no script runs here.")
  OwnerMap owner_map;

  Element* current = start;
  if (!current && !initial_focus) {
    current = document->SequentialFocusNavigationStartingPoint(type);
  }
  document->UpdateStyleAndLayout();

  ScopedFocusNavigation scope =
      current && IsInTreeScope(*current)
          ? ScopedFocusNavigation::CreateFor(*current, owner_map)
          : ScopedFocusNavigation::CreateForDocument(*document, owner_map);
  Element* element =
      FindFocusableElementAcrossFocusScopes(type, scope, owner_map);
  if (!element) {
    // Nothing to go to: the browser takes the focus, as Chrome's
    // ChromeClient::CanTakeFocus() always lets it, unless this is the
    // browser's own move into the page. The focus then is on its controls,
    // which a Page has none of, so the next move starts from the top
    // document again, as the browser's SetInitialFocus() would.
    if (!initial_focus) {
      document->ClearFocusedElement();
      document->SetSequentialFocusNavigationStartingPoint(nullptr);
      SetFocusedFrame(nullptr);
      return true;
    }
    // Else the focus wraps around.
    ScopedFocusNavigation document_scope =
        ScopedFocusNavigation::CreateForDocument(*DocumentOf(&*top_),
                                                 owner_map);
    element = FindFocusableElementRecursively(type, document_scope, owner_map);
    element = FindFocusableElementDescendingDownIntoFrameDocument(type, element,
                                                                  owner_map);
    if (!element) {
      return false;
    }
  }

  if (element == document->FocusedElement()) {
    // Back to the element that has the focus, from a frame or around.
    if (FocusedFrame() != frame) {
      SetFocusedFrame(frame);
      DispatchFocusEvent(*document, *element);
    }
    return true;
  }

  // A frame gets the focus rather than its element, but for a plugin
  // element that the keyboard can reach itself.
  HTMLFrameOwnerElement* const owner = AsFrameOwner(element);
  if (owner && (!(element->HasHTMLTagName(u"object") ||
                  element->HasHTMLTagName(u"embed")) ||
                !element->IsKeyboardFocusable())) {
    if (!owner->ContentFrame()) {
      return false;
    }
    document->ClearFocusedElement();
    // The events that this fired may have taken the frame away.
    if (Frame* const content_frame = owner->ContentFrame()) {
      SetFocusedFrame(content_frame);
    }
    return true;
  }

  DCHECK(element->IsFocusable());
  // Not SetFocusedElement(): an input and a textarea do more in Focus().
  Document& new_document = element->GetDocument();
  if (&new_document != document) {
    // The focus leaves this document.
    document->ClearFocusedElement();
    document->SetSequentialFocusNavigationStartingPoint(nullptr);
  }
  SetFocusedFrame(new_document.GetFrame());
  element->Focus(FocusParams(SelectionBehaviorOnFocus::kReset, type, {},
                             FocusTrigger::kUserGesture,
                             /*initiator_frame=*/nullptr, source_capabilities));
  return true;
}

}  // namespace mitto
