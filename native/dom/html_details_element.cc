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

#include "mitto/dom/html_details_element.h"

#include <utility>

#include "base/functional/bind.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_details_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/toggle_event.h"
#include "mitto/dom/window_tasks.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace {

// Whether `child`, a child of a <details>, is its first summary.
bool IsFirstSummary(const Node& child) {
  if (!child.IsElementNode() ||
      !static_cast<const Element&>(child).HasHTMLTagName(u"summary")) {
    return false;
  }
  for (const Element* before =
           static_cast<const Element&>(child).PreviousElementSibling();
       before; before = before->PreviousElementSibling()) {
    if (before->HasHTMLTagName(u"summary")) {
      return false;
    }
  }
  return true;
}

}  // namespace

// static
HTMLDetailsElement* HTMLDetailsElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLDetailsElement>(document);
}

HTMLDetailsElement::HTMLDetailsElement(Document& document)
    : HTMLElement(document, u"details") {}

HTMLDetailsElement::~HTMLDetailsElement() = default;

const bindings::WrapperTypeInfo* HTMLDetailsElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLDetailsElement::kWrapperTypeInfo;
}

bool HTMLDetailsElement::IsInteractiveContent() const {
  return true;
}

void HTMLDetailsElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(default_summary_);
  visitor->Trace(summary_slot_);
  visitor->Trace(content_slot_);
  visitor->Trace(pending_toggle_event_);
}

bool HTMLDetailsElement::IsOpen() const {
  return FindAttribute(u"open");
}

void HTMLDetailsElement::ToggleOpen() {
  if (IsOpen()) {
    RemoveAttribute(QualifiedName{.local_name = u"open"});
  } else {
    SetAttributeWithoutValidation(u"open", std::u16string());
  }
}

Element* HTMLDetailsElement::MainSummary() const {
  for (Element* child = FirstElementChild(); child;
       child = child->NextElementSibling()) {
    if (child->HasHTMLTagName(u"summary")) {
      return child;
    }
  }
  return default_summary_.Get();
}

// static
bool HTMLDetailsElement::IsContentSlot(const Element& element) {
  return element.ShadowPseudoId() == kIdDetailsContent;
}

Node::InsertionNotificationRequest HTMLDetailsElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      HTMLElement::InsertedInto(insertion_point);
  MaybeCloseForExclusivity();
  if (!content_slot_) {
    GetDocument().ScheduleShadowTreeUpdate(*this,
                                           is_shadow_tree_update_scheduled_);
  }
  return request;
}

void HTMLDetailsElement::DidMoveToNewDocument(Document& old_document) {
  HTMLElement::DidMoveToNewDocument(old_document);
  is_shadow_tree_update_scheduled_ = false;
}

HTMLSlotElement* HTMLDetailsElement::UserAgentSlotFor(const Node& child) const {
  return IsFirstSummary(child) ? summary_slot_.Get() : content_slot_.Get();
}

void HTMLDetailsElement::UpdateUserAgentShadowTree() {
  is_shadow_tree_update_scheduled_ = false;
  if (content_slot_ || !IsConnected()) {
    return;
  }
  // DidAddUserAgentShadowRoot(). A <style> in Blink's tree gives the summary
  // its look (UpdateStylesOfParts()), which no other element there goes by.
  Document& document = GetDocument();
  default_summary_ = HTMLElement::Create(document, u"summary");
  default_summary_->SetTextContent(Locale::DefaultLocale().QueryString(
      Locale::StringId::kDetailsWithoutSummaryLabel));
  summary_slot_ = HTMLSlotElement::Create(document);
  summary_slot_->ParserAppendChild(default_summary_.Get());
  content_slot_ = HTMLSlotElement::Create(document);
  content_slot_->SetShadowPseudoId(kIdDetailsContent);
  UpdateStylesOfParts();
  ShadowRoot& shadow_root = EnsureUserAgentShadowRoot();
  shadow_root.ParserAppendChild(summary_slot_.Get());
  shadow_root.ParserAppendChild(content_slot_.Get());
  // Its children are in the slots from now on.
  style_invalidation::DidChangeDocument(document);
}

void HTMLDetailsElement::UpdateStylesOfParts() {
  content_slot_->SetInlineStyleProperties(
      IsOpen() ? u"display: block;"
               : u"content-visibility: hidden; display: block;");
  default_summary_->SetInlineStyleProperties(
      IsOpen() ? u"display: list-item; counter-increment: list-item 0; "
                 u"list-style: disclosure-open inside;"
               : u"display: list-item; counter-increment: list-item 0; "
                 u"list-style: disclosure-closed inside;");
}

void HTMLDetailsElement::AttributeChanged(const QualifiedName& name,
                                          const std::u16string* old_value,
                                          const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"open") {
    const bool is_open = new_value;
    if (is_open == static_cast<bool>(old_value)) {
      return;
    }
    QueueToggleEvent(is_open);
    if (content_slot_) {
      UpdateStylesOfParts();
    }
    // Opening it closes the others of its name. Blink does so for a change
    // that is not the parser's or a copy's, whose element is in no tree with
    // others yet.
    if (is_open) {
      for (HTMLDetailsElement* const other : OtherElementsInNameGroup()) {
        other->RemoveAttribute(QualifiedName{.local_name = u"open"});
      }
    }
  } else if (name.local_name == u"name") {
    MaybeCloseForExclusivity();
  }
}

Node* HTMLDetailsElement::CloneWithoutChildren(Document& document) const {
  Node* const copy = HTMLElement::CloneWithoutChildren(document);
  // The copy has the same name in the same namespace, so it is a details
  // element too.
  auto* const details = static_cast<HTMLDetailsElement*>(copy);
  if (details->IsOpen()) {
    details->QueueToggleEvent(true);
  }
  return copy;
}

void HTMLDetailsElement::QueueToggleEvent(bool is_open) {
  const std::u16string new_state = is_open ? u"open" : u"closed";
  std::u16string old_state = is_open ? u"closed" : u"open";
  if (pending_toggle_event_) {
    old_state = pending_toggle_event_->OldState();
  }
  pending_toggle_event_ =
      ToggleEvent::CreateTrusted(u"toggle", old_state, new_state);
  const uint64_t task = ++toggle_task_;
  WindowTasks* const tasks = GetDocument().GetTasks();
  if (!tasks) {
    return;
  }
  tasks->PostTask(TaskType::kDOMManipulation,
                  base::BindOnce(
                      [](const cppgc::Persistent<HTMLDetailsElement>& details,
                         uint64_t task) {
                        if (details->toggle_task_ == task) {
                          details->DispatchPendingEvent();
                        }
                      },
                      cppgc::Persistent<HTMLDetailsElement>(this), task));
}

void HTMLDetailsElement::DispatchPendingEvent() {
  const cppgc::Persistent<ToggleEvent> event(pending_toggle_event_.Get());
  pending_toggle_event_ = nullptr;
  DispatchEvent(event.Get());
}

void HTMLDetailsElement::MaybeCloseForExclusivity() {
  if (Name().empty() || !IsOpen()) {
    return;
  }
  for (HTMLDetailsElement* const other : OtherElementsInNameGroup()) {
    if (other->IsOpen()) {
      ToggleOpen();
      return;
    }
  }
}

HeapValueVector<cppgc::Member<HTMLDetailsElement>>
HTMLDetailsElement::OtherElementsInNameGroup() {
  HeapValueVector<cppgc::Member<HTMLDetailsElement>> group;
  const std::u16string name = Name();
  if (name.empty()) {
    return group;
  }
  Node& root = TreeRoot();
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (node == this || !node->IsElementNode() ||
        !static_cast<Element*>(node)->HasHTMLTagName(u"details")) {
      continue;
    }
    auto* const details = static_cast<HTMLDetailsElement*>(node);
    if (details->Name() == name) {
      group.push_back(details);
    }
  }
  return group;
}

std::u16string HTMLDetailsElement::Name() const {
  const std::u16string* const name = FindAttribute(u"name");
  return name ? *name : std::u16string();
}

}  // namespace mitto
