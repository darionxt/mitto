// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Motorola Mobility, Inc.  All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/html_option_element.cc

#include "mitto/dom/html_option_element.h"

#include "base/functional/bind.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_option_element.h"
#include "mitto/css/css_selector.h"
#include "mitto/dom/character_data.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/html_data_list_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_opt_group_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_select_element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/html_span_element.h"
#include "mitto/dom/mutation_observer.h"
#include "mitto/dom/option_list.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/text.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

// Blink's OptionTextObserver: a mutation observer of the option's own, of
// its descendants' children and data, whose records tell the option that its
// text may have changed, and which queue the delivery of every observer as
// a page's do.
class OptionTextObserver final : public MutationObserver::Delegate {
 public:
  explicit OptionTextObserver(HTMLOptionElement& option)
      : option_(&option), observer_(MutationObserver::Create(this)) {
    bindings::MutationObserverInit init;
    init.character_data = true;
    init.child_list = true;
    init.subtree = true;
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    observer_->Observe(option_.Get(), init, exception_state);
    DCHECK(!exception_state.HadException());
  }

  ExecutionContext* GetExecutionContext() const override {
    return option_->GetDocument().ContextWindow();
  }

  void Deliver(const std::vector<cppgc::Persistent<MutationRecord>>& records,
               MutationObserver& observer) override {
    option_->DidChangeTextContent();
  }

  void Disconnect() { observer_->Disconnect(); }

  void Trace(cppgc::Visitor* visitor) const override {
    visitor->Trace(option_);
    visitor->Trace(observer_);
    MutationObserver::Delegate::Trace(visitor);
  }

 private:
  const cppgc::Member<HTMLOptionElement> option_;
  const cppgc::Member<MutationObserver> observer_;
};

// static
HTMLOptionElement* HTMLOptionElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLOptionElement>(document);
}

HTMLOptionElement::HTMLOptionElement(Document& document)
    : HTMLElement(document, u"option") {}

HTMLOptionElement::~HTMLOptionElement() = default;

const bindings::WrapperTypeInfo* HTMLOptionElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLOptionElement::kWrapperTypeInfo;
}

void HTMLOptionElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(nearest_ancestor_select_);
  visitor->Trace(nearest_ancestor_optgroup_);
  visitor->Trace(text_observer_);
  visitor->Trace(label_container_);
  visitor->Trace(slot_);
}

// static
HTMLOptionElement* HTMLOptionElement::CreateForJSConstructor(
    const std::u16string& data,
    const std::optional<std::u16string>& value,
    bool default_selected,
    bool selected) {
  Document& document = Window::Current().GetDocument();
  HTMLOptionElement* const element = Create(document);
  // A new option takes a text child without the checks that could throw.
  if (!data.empty()) {
    element->ParserAppendChild(document.CreateTextNode(data));
  }
  if (value) {
    element->SetValue(*value);
  }
  if (default_selected) {
    element->SetAttributeWithoutValidation(u"selected", u"");
  }
  element->SetSelected(selected);
  return element;
}

bool HTMLOptionElement::MatchesDefaultPseudoClass() const {
  return FindAttribute(u"selected") != nullptr;
}

// The :enabled and :disabled selectors have special behavior for option
// elements which is separate from their normal disabledness state. The
// selectors depend on whether the ancestor select is disabled, but the internal
// state does not. See https://github.com/w3c/csswg-drafts/issues/13383
bool HTMLOptionElement::MatchesEnabledPseudoClass() const {
  return !MatchesDisabledPseudoClass();
}

bool HTMLOptionElement::MatchesDisabledPseudoClass() const {
  if (IsDisabledFormControl()) {
    return true;
  }
  if (nearest_ancestor_select_ &&
      nearest_ancestor_select_->IsDisabledFormControl()) {
    return true;
  }
  return false;
}

std::u16string HTMLOptionElement::Text() const {
  return CollapsedText();
}

void HTMLOptionElement::SetText(const std::u16string& text) {
  // Changing the text causes a recalc of a select's items, which will reset the
  // selected index to the first item if the select is single selection with a
  // menu list.  We attempt to preserve the selected item.
  HTMLSelectElement* const select = OwnerSelectElement();
  const bool select_is_menu_list = select && select->UsesMenuList();
  const int32_t old_selected_index =
      select_is_menu_list ? select->SelectedIndex() : -1;

  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  SetTextContentForBinding(bindings::TrustedString{text}, exception_state);

  if (select_is_menu_list && select->SelectedIndex() != old_selected_index) {
    select->SetSelectedIndex(old_selected_index);
  }
}

int32_t HTMLOptionElement::Index() const {
  // It would be faster to cache the index, but harder to get it right in all
  // cases.

  HTMLSelectElement* const select_element = OwnerSelectElement();
  if (!select_element) {
    return 0;
  }

  int32_t option_index = 0;
  for (const HTMLOptionElement& option : select_element->GetOptionList()) {
    if (&option == this) {
      return option_index;
    }
    ++option_index;
  }

  return 0;
}

int32_t HTMLOptionElement::ListIndex() const {
  if (HTMLSelectElement* const select_element = OwnerSelectElement()) {
    return select_element->ListIndexForOption(*this);
  }
  return -1;
}

void HTMLOptionElement::AttributeChanged(const QualifiedName& name,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  // ParseAttribute().
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"value") {
    if (HTMLDataListElement* const data_list = OwnerDataListElement()) {
      data_list->OptionElementChildrenChanged();
    }
  } else if (name.local_name == u"selected") {
    if (!old_value != !new_value && !is_dirty_) {
      SetSelected(new_value != nullptr);
    }
  } else if (name.local_name == u"label") {
    if (HTMLSelectElement* const select = OwnerSelectElement()) {
      select->OptionElementChildrenChanged(*this);
    }
    UpdateLabel();
  }
}

void HTMLOptionElement::DidCloneAttributes() {
  HTMLElement::DidCloneAttributes();
  // Blink's CloneAttributesFrom() passes each attribute of the copy through
  // AttributeChanged(), whose selected attribute selects the clean copy.
  if (FindAttribute(u"selected") && !is_dirty_) {
    SetSelected(true);
  }
}

void HTMLOptionElement::SetMultiSelectFocusedState(bool focused) {
  if (is_multi_select_focused_ == focused) {
    return;
  }
  is_multi_select_focused_ = focused;
  PseudoStateChanged(CssPseudoType::kMultiSelectFocus);
}

bool HTMLOptionElement::IsDisplayNone() {
  // The picker is in `display: none` while it is closed, and with the base
  // look its options only have a style once one asks for it.
  const HTMLSelectElement* const select = OwnerSelectElement();
  for (Element* element = this;
       element && element != select &&
       !HTMLSelectElement::IsPopoverPickerElement(*element);
       element = element->FlatTreeParentElement()) {
    const ComputedStyle* const style = element->EnsureComputedStyle();
    if (!style || style->Display() == EDisplay::kNone) {
      return true;
    }
  }
  return false;
}

void HTMLOptionElement::AccessKeyAction() {
  if (HTMLSelectElement* const select = OwnerSelectElement()) {
    select->SelectOptionByAccessKey(this);
  }
}

std::u16string HTMLOptionElement::Value() const {
  if (const std::u16string* const value = FindAttribute(u"value")) {
    return *value;
  }
  return CollapsedText();
}

void HTMLOptionElement::SetValue(const std::u16string& value) {
  SetAttributeWithoutValidation(u"value", value);
}

void HTMLOptionElement::SetSelected(bool selected) {
  if (is_selected_ == selected) {
    return;
  }

  SetSelectedState(selected);

  if (HTMLSelectElement* const select = OwnerSelectElement()) {
    select->OptionSelectionStateChanged(this, selected);
  }
}

void HTMLOptionElement::SetSelectedForBinding(bool selected) {
  const bool was_selected = is_selected_;
  SetSelected(selected);

  // As of December 2015, the HTML specification says the dirtiness becomes
  // true by |selected| setter unconditionally. However it caused a real bug,
  // crbug.com/570367, and is not compatible with other browsers.
  // Firefox seems not to set dirtiness if an option is owned by a select
  // element and selectedness is not changed.
  if (OwnerSelectElement() && was_selected == is_selected_) {
    return;
  }

  is_dirty_ = true;
}

void HTMLOptionElement::SetSelectedState(bool selected,
                                         bool skip_mutation_observer_update) {
  if (is_selected_ == selected) {
    return;
  }

  is_selected_ = selected;
  PseudoStateChanged(CssPseudoType::kChecked);

  if (HTMLSelectElement* const select = OwnerSelectElement()) {
    select->InvalidateSelectedItems();
  }

  if (!skip_mutation_observer_update) {
    UpdateMutationObserver(/*in_style_recalc=*/false);
  }
}

void HTMLOptionElement::ChildrenChanged(ChildrenChangeType type,
                                        Node& child,
                                        bool by_parser) {
  HTMLElement::ChildrenChanged(type, child, by_parser);
  const bool is_first_element =
      type == ChildrenChangeType::kElementInserted && !was_element_inserted_;
  was_element_inserted_ |= is_first_element;
  if (IsRemovingAllChildren() && FirstChild()) {
    // Blink hears of them all at once.
    return;
  }
  DidChangeTextContent();

  // If an element is inserted, We need to use MutationObserver to detect
  // textContent changes.
  if (is_first_element) {
    UpdateMutationObserver(/*in_style_recalc=*/false);
  }
}

void HTMLOptionElement::UpdateMutationObserver(bool in_style_recalc) {
  if (NeedsMutationObserver()) {
    if (!text_observer_) {
      if (in_style_recalc) {
        PostLabelUpdate();
      } else {
        DidChangeTextContent();
      }
      text_observer_ =
          bindings::MakeGarbageCollected<OptionTextObserver>(*this);
    }
  } else if (text_observer_) {
    text_observer_->Disconnect();
    text_observer_ = nullptr;
  }
}

bool HTMLOptionElement::NeedsMutationObserver() const {
  if (!was_element_inserted_) {
    return false;
  }

  HTMLSelectElement* const select = OwnerSelectElement();
  if (!select) {
    return false;
  }

  if (select->UsesMenuList()) {
    // The author's button may be rendered instead of the MenuListInnerElement.
    // Otherwise, if this option is selected, then it is being rendered in the
    // MenuListInnerElement.
    return !(select->IsAppearanceBase() && select->HasSlottedButton()) &&
           Selected();
  }
  // If style recalc hasn't been done yet, then don't eagerly create a
  // MutationObserver.
  return select->GetComputedStyle() && !select->IsAppearanceBase();
}

void HTMLOptionElement::DidChangeTextContent() {
  if (HTMLDataListElement* const data_list = OwnerDataListElement()) {
    data_list->OptionElementChildrenChanged();
  }
  if (HTMLSelectElement* const select = OwnerSelectElement()) {
    select->OptionElementChildrenChanged(*this);
  }
  UpdateLabel();
}

void HTMLOptionElement::PostLabelUpdate() {
  Window* const window = GetDocument().DefaultView();
  if (is_label_update_posted_ || !window) {
    return;
  }
  is_label_update_posted_ = true;
  PostWindowTask(
      window, TaskType::kDOMManipulation,
      base::BindOnce(
          [](const cppgc::WeakPersistent<HTMLOptionElement>& option) {
            if (option) {
              option->is_label_update_posted_ = false;
              option->DidChangeTextContent();
            }
          },
          cppgc::WeakPersistent<HTMLOptionElement>(this)));
}

void HTMLOptionElement::UpdateLabel() {
  // It hears of each of several nodes that come at once when they are all here,
  // and of many of them it would read the text as often.
  const uint64_t version = GetDocument().DomTreeVersion();
  if (was_element_inserted_ && label_text_version_ != version) {
    label_text_ = CollapsedText();
    label_text_version_ = version;
  }
  ScheduleShadowTreeUpdate();
}

void HTMLOptionElement::ScheduleShadowTreeUpdate() {
  // An option of a drop-down has a style in the closed picker too, and so
  // would the elements in it without its slot, which hides them.
  if (label_container_ || was_element_inserted_ || !nearest_ancestor_select_ ||
      !nearest_ancestor_select_->UsesMenuList()) {
    GetDocument().ScheduleShadowTreeUpdate(*this,
                                           is_shadow_tree_update_scheduled_);
  }
}

void HTMLOptionElement::DidRecalcStyle(const ComputedStyle& style) {
  HTMLElement::DidRecalcStyle(style);
  if (!label_container_ && style.Display() != EDisplay::kNone &&
      !style.IsEnsuredInDisplayNone() && !IsInClosedPicker()) {
    GetDocument().ScheduleShadowTreeUpdate(*this,
                                           is_shadow_tree_update_scheduled_);
  }
}

bool HTMLOptionElement::IsInClosedPicker() const {
  const Element* const picker =
      nearest_ancestor_select_
          ? nearest_ancestor_select_->PopoverPickerElement()
          : nullptr;
  const ComputedStyle* const style =
      picker ? picker->LastComputedStyle().get() : nullptr;
  return style && style->Display() == EDisplay::kNone;
}

HTMLSlotElement* HTMLOptionElement::UserAgentSlotFor(const Node& child) const {
  // Slots go by name here, and this one has none.
  const std::u16string* const name =
      child.IsElementNode()
          ? static_cast<const Element&>(child).FindAttribute(u"slot")
          : nullptr;
  return name && !name->empty() ? nullptr : slot_.Get();
}

void HTMLOptionElement::UpdateUserAgentShadowTree() {
  is_shadow_tree_update_scheduled_ = false;
  if (!IsConnected()) {
    return;
  }
  if (!label_container_) {
    // DidAddUserAgentShadowRoot().
    label_container_ = HTMLSpanElement::Create(GetDocument());
    label_container_->SetShadowPseudoId(kPseudoOptionLabelContainer);
    label_container_->SetAttributeWithoutValidation(u"aria-hidden", u"true");
    slot_ = HTMLSlotElement::Create(GetDocument());
    slot_->SetShadowPseudoId(kPseudoOptionSlot);
    ShadowRoot& shadow_root = EnsureUserAgentShadowRoot();
    shadow_root.ParserAppendChild(label_container_.Get());
    shadow_root.ParserAppendChild(slot_.Get());
    // Its children are in the slot from now on.
    style_invalidation::DidChangeDocument(GetDocument());
  }
  const std::u16string* const attribute = FindAttribute(u"label");
  const std::u16string label =
      was_element_inserted_ && (!attribute || attribute->empty())
          ? label_text_
          : DisplayLabel();
  if (label_container_->DescendantTextContent() != label) {
    label_container_->SetTextContent(label);
  }
}

void HTMLOptionElement::DidMoveToNewDocument(Document& old_document) {
  HTMLElement::DidMoveToNewDocument(old_document);
  is_shadow_tree_update_scheduled_ = false;
  label_text_version_.reset();
}

HTMLDataListElement* HTMLOptionElement::OwnerDataListElement() const {
  // Traversal<HTMLDataListElement>::FirstAncestor().
  for (Element* ancestor = ParentElement(); ancestor;
       ancestor = ancestor->ParentElement()) {
    if (ancestor->HasHTMLTagName(u"datalist")) {
      return static_cast<HTMLDataListElement*>(ancestor);
    }
  }
  return nullptr;
}

std::u16string HTMLOptionElement::Label() const {
  if (const std::u16string* const label = FindAttribute(u"label")) {
    return *label;
  }
  return CollapsedText();
}

std::u16string HTMLOptionElement::DisplayLabel() const {
  // If the label attribute is set and is not an empty string, then use its
  // value. Otherwise, use inner text.
  const std::u16string* const label = FindAttribute(u"label");
  return label && !label->empty() ? *label : CollapsedText();
}

std::u16string HTMLOptionElement::TextIndentedToRespectGroupLabel() const {
  return nearest_ancestor_optgroup_ ? u"    " + DisplayLabel() : DisplayLabel();
}

void HTMLOptionElement::SetLabel(const std::u16string& label) {
  SetAttributeWithoutValidation(u"label", label);
}

bool HTMLOptionElement::OwnElementDisabled() const {
  return FindAttribute(u"disabled") != nullptr;
}

bool HTMLOptionElement::IsDisabledFormControl() const {
  if (OwnElementDisabled()) {
    return true;
  }
  return nearest_ancestor_optgroup_ &&
         nearest_ancestor_optgroup_->IsDisabledFormControl();
}

std::u16string HTMLOptionElement::CollectOptionInnerText() const {
  std::u16string text;
  for (const Node* node = FirstChild(); node;) {
    if (node->IsTextNode()) {
      text += static_cast<const CharacterData*>(node)->Data();
    }
    // Text nodes inside script elements are not part of the option text.
    const auto* const element =
        node->IsElementNode() ? static_cast<const Element*>(node) : nullptr;
    const bool is_script =
        element && element->LocalName() == u"script" &&
        element->NamespaceURI() &&
        (*element->NamespaceURI() == html_names::kXhtmlNamespace ||
         *element->NamespaceURI() == html_names::kSvgNamespace);
    node = is_script ? node->NextInTreeSkippingChildren(this)
                     : node->NextInTree(this);
  }
  return text;
}

std::u16string HTMLOptionElement::CollapsedText() const {
  return CollapseHTMLSpaces(CollectOptionInnerText());
}

HTMLElement* HTMLOptionElement::FormForBinding() const {
  if (HTMLSelectElement* const select_element = OwnerSelectElement()) {
    return select_element->FormForBinding();
  }

  return nullptr;
}

void HTMLOptionElement::WalkAncestorsAndUpdate() {
  const HTMLSelectElement::SelectOptgroupDatalist ancestors =
      HTMLSelectElement::WalkAncestorsForRelatedParts(*this);
  nearest_ancestor_select_ = ancestors.select;
  nearest_ancestor_optgroup_ = ancestors.optgroup;
}

Node::InsertionNotificationRequest HTMLOptionElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest return_value =
      HTMLElement::InsertedInto(insertion_point);

  HTMLSelectElement* const old_ancestor_select = nearest_ancestor_select_;
  WalkAncestorsAndUpdate();
  ScheduleShadowTreeUpdate();

  if (nearest_ancestor_select_ &&
      nearest_ancestor_select_ != old_ancestor_select) {
    CHECK(!old_ancestor_select);
    nearest_ancestor_select_->OptionInserted(*this, Selected());
  }

  if (Selected() && nearest_ancestor_select_) {
    if (!GetDocument().StatePreservingAtomicMoveInProgress()) {
      return InsertionNotificationRequest::
          kInsertionShouldCallDidNotifySubtreeInsertions;
    } else if (nearest_ancestor_select_
                   ->HasDescendantSelectedcontentElements()) {
      HTMLSelectElement::EnqueueAgentMicrotask(
          GetDocument(),
          base::BindOnce(
              [](cppgc::WeakPersistent<HTMLSelectElement> select) {
                if (select) {
                  select->UpdateAllSelectedcontents();
                }
              },
              cppgc::WeakPersistent<HTMLSelectElement>(
                  nearest_ancestor_select_.Get())));
    }
  }
  return return_value;
}

void HTMLOptionElement::DidNotifySubtreeInsertionsToDocument() {
  if (Selected() && nearest_ancestor_select_) {
    if (nearest_ancestor_select_->IsMultiple()) {
      nearest_ancestor_select_->UpdateAllSelectedcontentsMultiple();
    } else {
      nearest_ancestor_select_->UpdateAllSelectedcontentsSingle(this);
    }
  }
}

void HTMLOptionElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);

  HTMLSelectElement* const old_ancestor_select = nearest_ancestor_select_;
  WalkAncestorsAndUpdate();

  if (nearest_ancestor_select_ != old_ancestor_select) {
    // We should only get here if we are being removed from a <select>
    CHECK(!nearest_ancestor_select_);
    CHECK(old_ancestor_select);
    const bool should_skip_option_removed =
        !ParentNode() && &insertion_point == old_ancestor_select;
    if (!should_skip_option_removed) {
      // If this option was removed from a select element as a direct child,
      // then let HTMLSelectElement::ChildrenChanged make the call to
      // OptionRemoved in order to avoid
      // https://issues.chromium.org/issues/444330901
      old_ancestor_select->OptionRemoved(*this);
    }
  }
}

void HTMLOptionElement::FinishParsingChildren() {
  if (Selected()) {
    if (HTMLSelectElement* const select = OwnerSelectElement()) {
      if (!select->IsMultiple()) {
        select->UpdateAllSelectedcontentsSingle(this);
      }
    }
  }
}

Element::FocusableState HTMLOptionElement::SupportsFocus() const {
  const FocusableState superclass_focusable = HTMLElement::SupportsFocus();
  if (const HTMLSelectElement* const select = OwnerSelectElement();
      select && select->UsesMenuList()) {
    return FocusableState::kNotFocusable;
  }
  return superclass_focusable;
}

}  // namespace mitto
