// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/html_opt_group_element.cc

#include "mitto/dom/html_opt_group_element.h"

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_opt_group_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/xpath_util.h"

namespace mitto {

namespace {

// Whether FirstChildLegend() finds one.
bool HasLegendChild(const HTMLOptGroupElement& optgroup) {
  for (const Element* child = optgroup.FirstElementChild(); child;
       child = child->NextElementSibling()) {
    if (child->HasHTMLTagName(u"legend")) {
      return true;
    }
  }
  return false;
}

}  // namespace

// static
HTMLOptGroupElement* HTMLOptGroupElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLOptGroupElement>(document);
}

HTMLOptGroupElement::HTMLOptGroupElement(Document& document)
    : HTMLElement(document, u"optgroup") {}

HTMLOptGroupElement::~HTMLOptGroupElement() = default;

const bindings::WrapperTypeInfo* HTMLOptGroupElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLOptGroupElement::kWrapperTypeInfo;
}

void HTMLOptGroupElement::AccessKeyAction() {
  HTMLSelectElement* const select = OwnerSelectElement();
  // Send to the parent to bring focus to the list box.
  if (select && !select->IsFocused()) {
    select->AccessKeyAction();
  }
}

void HTMLOptGroupElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(owner_select_);
  visitor->Trace(label_);
  visitor->Trace(slot_);
}

void HTMLOptGroupElement::ScheduleShadowTreeUpdate() {
  GetDocument().ScheduleShadowTreeUpdate(*this,
                                         is_shadow_tree_update_scheduled_);
}

HTMLSlotElement* HTMLOptGroupElement::UserAgentSlotFor(
    const Node& child) const {
  return slot_.Get();
}

void HTMLOptGroupElement::UpdateUserAgentShadowTree() {
  is_shadow_tree_update_scheduled_ = false;
  if (!IsConnected()) {
    return;
  }
  if (!label_) {
    // DidAddUserAgentShadowRoot().
    label_ = HTMLDivElement::Create(GetDocument());
    label_->SetAttributeWithoutValidation(u"aria-hidden", u"true");
    label_->SetShadowPseudoId(kPseudoOptGroupLabel);
    slot_ = HTMLSlotElement::Create(GetDocument());
    ShadowRoot& shadow_root = EnsureUserAgentShadowRoot();
    shadow_root.ParserAppendChild(label_.Get());
    shadow_root.ParserAppendChild(slot_.Get());
    // Its children are in the slot from now on.
    style_invalidation::DidChangeDocument(GetDocument());
  }
  // UpdateGroupLabel().
  const std::u16string* const attribute = FindAttribute(u"label");
  const std::u16string text =
      attribute ? xpath::SimplifyWhiteSpace(*attribute) : std::u16string();
  if (label_->DescendantTextContent() != text) {
    label_->SetTextContent(text);
  }
  // If the author provides a <legend> element to replace the label attribute,
  // then don't render the label element because it would result in an unwanted
  // empty line. Otherwise, always render the label element, even if it results
  // in an empty line.
  const bool has_legend = HasLegendChild(*this);
  if (has_legend != is_label_hidden_) {
    is_label_hidden_ = has_legend;
    if (has_legend) {
      label_->SetInlineStyleProperties(u"display: none;");
    } else {
      label_->RemoveAttribute(u"style");
    }
  }
}

void HTMLOptGroupElement::DidMoveToNewDocument(Document& old_document) {
  HTMLElement::DidMoveToNewDocument(old_document);
  is_shadow_tree_update_scheduled_ = false;
}

void HTMLOptGroupElement::ChildrenChanged(ChildrenChangeType type,
                                          Node& child,
                                          bool by_parser) {
  HTMLElement::ChildrenChanged(type, child, by_parser);
  if (child.IsElementNode() &&
      static_cast<Element&>(child).HasHTMLTagName(u"legend")) {
    ScheduleShadowTreeUpdate();
  }
}

void HTMLOptGroupElement::AttributeChanged(const QualifiedName& name,
                                           const std::u16string* old_value,
                                           const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (!name.namespace_uri && name.local_name == u"label") {
    ScheduleShadowTreeUpdate();
  }
}

bool HTMLOptGroupElement::IsDisabledFormControl() const {
  return FindAttribute(u"disabled") != nullptr;
}

// The :enabled and :disabled selectors have special behavior for option
// elements which is separate from their normal disabledness state. The
// selectors depend on whether the ancestor select is disabled, but the internal
// state does not. See https://github.com/w3c/csswg-drafts/issues/13383
bool HTMLOptGroupElement::MatchesEnabledPseudoClass() const {
  return !MatchesDisabledPseudoClass();
}

bool HTMLOptGroupElement::MatchesDisabledPseudoClass() const {
  if (IsDisabledFormControl()) {
    return true;
  }
  if (owner_select_ && owner_select_->IsDisabledFormControl()) {
    return true;
  }
  return false;
}

Node::InsertionNotificationRequest HTMLOptGroupElement::InsertedInto(
    Node& insertion_point) {
  HTMLElement::InsertedInto(insertion_point);

  owner_select_ = HTMLSelectElement::WalkAncestorsForRelatedParts(*this).select;
  if (owner_select_) {
    owner_select_->OptGroupInsertedOrRemoved(*this);
  }
  ScheduleShadowTreeUpdate();

  if (HTMLSelectElement* const select = OwnerSelectElement()) {
    if (&insertion_point == select) {
      select->OptGroupInsertedOrRemoved(*this);
    }
  }
  return InsertionNotificationRequest::kInsertionDone;
}

void HTMLOptGroupElement::RemovedFrom(Node& insertion_point) {
  HTMLSelectElement* const new_ancestor_select =
      HTMLSelectElement::WalkAncestorsForRelatedParts(*this).select;
  if (owner_select_ != new_ancestor_select) {
    // When removing, we can only lose an associated <select>
    CHECK(owner_select_);
    CHECK(!new_ancestor_select);
    owner_select_->OptGroupInsertedOrRemoved(*this);
    owner_select_ = new_ancestor_select;
  }

  HTMLElement::RemovedFrom(insertion_point);
}

Element::FocusableState HTMLOptGroupElement::SupportsFocus() const {
  if (const HTMLSelectElement* const select = OwnerSelectElement();
      select && select->UsesMenuList()) {
    return FocusableState::kNotFocusable;
  }
  return HTMLElement::SupportsFocus();
}

}  // namespace mitto
