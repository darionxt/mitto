// Copyright (C) 2010, 2011 Nokia Corporation and/or its subsidiary(-ies)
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
// The HTML Standard's details element: opening or closing it fires a toggle
// event in a task, a click on its first summary opens or closes it, and
// opening one of a name closes the others of that name in its tree, as
// Blink's HTMLDetailsElement does. Its shadow tree of the user agent's has a
// slot for its summary, which shows one of its own where there is none, and a
// slot for all else, `::details-content`, which hides that while it is closed.
//
// Upstream: third_party/blink/renderer/core/html/html_details_element.h
// Upstream: third_party/blink/renderer/core/html/html_details_element.cc

#ifndef MITTO_DOM_HTML_DETAILS_ELEMENT_H_
#define MITTO_DOM_HTML_DETAILS_ELEMENT_H_

#include <stdint.h>

#include <string>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class ToggleEvent;

class HTMLDetailsElement final : public HTMLElement {
 public:
  static HTMLDetailsElement* Create(Document& document);

  explicit HTMLDetailsElement(Document& document);
  ~HTMLDetailsElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;
  // HTMLElement's: details are interactive content.
  bool IsInteractiveContent() const override;

  // Whether it has the open attribute.
  bool IsOpen() const;
  // Opens it if it is closed and closes it if it is open, as Blink's
  // ToggleOpen() sets the open attribute.
  void ToggleOpen();
  // Its first summary child, or else that of its shadow tree, which a click
  // opens or closes it by. Null if it has neither, as it has no such tree yet.
  Element* MainSummary() const;
  // The slot in its shadow tree for all but its summary, or null while it has
  // no such tree.
  HTMLSlotElement* ContentSlot() const { return content_slot_.Get(); }
  // Whether `element` is that slot of a details element.
  static bool IsContentSlot(const Element& element);

  // Node:
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  // Element:
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  HTMLSlotElement* UserAgentSlotFor(const Node& child) const override;
  void UpdateUserAgentShadowTree() override;
  void DidMoveToNewDocument(Document& old_document) override;

 protected:
  // Node: Blink's copy sets its attributes as the parser does, so an open one
  // fires a toggle event too.
  Node* CloneWithoutChildren(Document& document) const override;

 private:
  // Blink's ParseAttribute() for open: a toggle event in a task of the DOM
  // manipulation task source, which replaces the one still to fire and keeps
  // its old state, as Blink posts a new task and cancels the one before.
  void QueueToggleEvent(bool is_open);
  void DispatchPendingEvent();
  // Blink's MaybeCloseForExclusivity(): an open one that joins a name group
  // with another open one closes itself.
  void MaybeCloseForExclusivity();
  // The other details elements of its name in its tree, in tree order, none
  // for no name.
  HeapValueVector<cppgc::Member<HTMLDetailsElement>> OtherElementsInNameGroup();
  std::u16string Name() const;
  // Has the parts of its shadow tree look as it is open or closed.
  void UpdateStylesOfParts();

  cppgc::Member<HTMLElement> default_summary_;
  cppgc::Member<HTMLSlotElement> summary_slot_;
  cppgc::Member<HTMLSlotElement> content_slot_;
  bool is_shadow_tree_update_scheduled_ = false;
  cppgc::Member<ToggleEvent> pending_toggle_event_;
  // Which queued task fires the pending event: only the last one queued.
  uint64_t toggle_task_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_DETAILS_ELEMENT_H_
