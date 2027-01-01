// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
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
// Upstream: third_party/blink/renderer/core/html/forms/html_select_element.cc

#include "mitto/dom/html_select_element.h"

#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_select_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/html_collection.h"
#include "mitto/dom/html_elements.h"
#include "mitto/dom/html_opt_group_element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_options_collection.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_selected_content_element.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/select_type.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/type_ahead.h"
#include "mitto/dom/window.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace {

// https://html.spec.whatwg.org/#dom-htmloptionscollection-length
constexpr uint32_t kMaxListItems = 100000;

// Default size when the multiple attribute is present but size attribute is
// absent.
constexpr uint32_t kDefaultListBoxSize = 4;

// ElementTraversal::Next() and NextSkippingChildren() within `root`.
Element* NextElement(const Node& node, const Node& root, bool skip_children) {
  for (Node* next = skip_children ? node.NextInTreeSkippingChildren(&root)
                                  : node.NextInTree(&root);
       next; next = next->NextInTree(&root)) {
    if (next->IsElementNode()) {
      return static_cast<Element*>(next);
    }
  }
  return nullptr;
}

// The document's window, which a console warning goes to.
void AddConsoleWarning(Document& document, std::string text) {
  if (Window* const window = document.DefaultView()) {
    window->AddConsoleMessage(ConsoleLevel::kWarning, std::move(text));
  }
}

// Whether `node` comes after `other` in tree order, both descendants of
// `select`, as TreeOrderedList::Add() asks compareDocumentPosition(): by their
// ancestors up to the select and the order of the children where those part,
// where Node::CompareDocumentPosition() would walk on to the end of the tree.
bool FollowsWithinSelect(const Node& node,
                         const Node& other,
                         const HTMLSelectElement& select) {
  CPPGC_PLUGIN_IGNORE("|node| holds its ancestors.")
  std::vector<const Node*> node_ancestors;
  for (const Node* ancestor = &node; ancestor && ancestor != &select;
       ancestor = ancestor->ParentNode()) {
    node_ancestors.push_back(ancestor);
  }
  CPPGC_PLUGIN_IGNORE("|other| holds its ancestors.")
  std::vector<const Node*> other_ancestors;
  for (const Node* ancestor = &other; ancestor && ancestor != &select;
       ancestor = ancestor->ParentNode()) {
    other_ancestors.push_back(ancestor);
  }
  auto node_it = node_ancestors.rbegin();
  auto other_it = other_ancestors.rbegin();
  while (node_it != node_ancestors.rend() &&
         other_it != other_ancestors.rend() && *node_it == *other_it) {
    ++node_it;
    ++other_it;
  }
  if (node_it == node_ancestors.rend()) {
    // `node` holds `other`, so it comes first.
    return false;
  }
  if (other_it == other_ancestors.rend()) {
    return true;
  }
  for (const Node* sibling = (*other_it)->NextSibling(); sibling;
       sibling = sibling->NextSibling()) {
    if (sibling == *node_it) {
      return true;
    }
  }
  return false;
}

}  // namespace

// static
HTMLSelectElement* HTMLSelectElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLSelectElement>(document);
}

HTMLSelectElement::HTMLSelectElement(Document& document)
    : HTMLFormControlElement(document, u"select") {
  // Make sure SelectType is created after initializing |uses_menu_list_|.
  select_type_ = SelectType::Create(*this);
}

HTMLSelectElement::~HTMLSelectElement() = default;

const bindings::WrapperTypeInfo* HTMLSelectElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLSelectElement::kWrapperTypeInfo;
}

void HTMLSelectElement::AccessKeyAction() {
  Focus(FocusParams(FocusTrigger::kUserGesture));
  HTMLFormControlElement::AccessKeyAction();
}

void HTMLSelectElement::Trace(cppgc::Visitor* visitor) const {
  HTMLFormControlElement::Trace(visitor);
  visitor->Trace(list_items_);
  visitor->Trace(descendant_selectedcontents_);
  visitor->Trace(options_removed_with_all_children_);
  visitor->Trace(last_on_change_option_);
  visitor->Trace(select_type_);
  visitor->Trace(options_);
  visitor->Trace(selected_options_);
}

int32_t HTMLSelectElement::DefaultTabIndex() const {
  return 0;
}

bool HTMLSelectElement::MayTriggerVirtualKeyboard() const {
  return true;
}

bool HTMLSelectElement::SupportsBaseAppearance(
    AppearanceValue appearance) const {
  return appearance == AppearanceValue::kBaseSelect &&
         !(UsesMenuList() && IsMultiple());
}

bool HTMLSelectElement::IsAppearanceBase() const {
  const ComputedStyle* const style = GetComputedStyle();
  return style && SupportsBaseAppearance(style->EffectiveAppearance());
}

bool HTMLSelectElement::HasSlottedButton() const {
  const Element* const child = UsesMenuList() ? FirstElementChild() : nullptr;
  return child && child->HasHTMLTagName(u"button");
}

bool HTMLSelectElement::MatchesHasSlottedButton() const {
  if (!GetLayoutObject()) {
    had_slotted_button_ = HasSlottedButton();
  }
  return had_slotted_button_;
}

Element* HTMLSelectElement::InnerElement() const {
  return select_type_->InnerElement();
}

Element* HTMLSelectElement::PopoverPickerElement() const {
  return select_type_->PopoverPickerElement();
}

// static
bool HTMLSelectElement::IsPopoverPickerElement(const Element& element) {
  return element.IsInUserAgentShadowRoot() &&
         element.ShadowPseudoId() == kPseudoPickerSelect;
}

std::u16string HTMLSelectElement::MultipleOptionsSelectedText(
    uint32_t selected_count) const {
  Locale& locale = Locale::DefaultLocale();
  return locale.QueryString(Locale::StringId::kSelectMenuListText,
                            locale.ConvertToLocalizedNumber(base::ASCIIToUTF16(
                                base::NumberToString(selected_count))));
}

void HTMLSelectElement::OptionElementChildrenChanged(
    const HTMLOptionElement& option) {
  // A menu list is as wide as its widest option, but one that isn't selected
  // makes it no wider or narrower here, as in Blink.
  if (UsesMenuList() && option.Selected()) {
    ScheduleShadowTreeUpdate();
  }
}

Node::InsertionNotificationRequest HTMLSelectElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      HTMLFormControlElement::InsertedInto(insertion_point);
  if (insertion_point.IsConnected()) {
    ScheduleShadowTreeUpdate();
  }
  return request;
}

void HTMLSelectElement::DidMoveToNewDocument(Document& old_document) {
  HTMLFormControlElement::DidMoveToNewDocument(old_document);
  is_shadow_tree_update_scheduled_ = false;
}

HTMLSlotElement* HTMLSelectElement::UserAgentSlotFor(const Node& child) const {
  return select_type_->SlotFor(child);
}

void HTMLSelectElement::ScheduleShadowTreeUpdate() {
  GetDocument().ScheduleShadowTreeUpdate(*this,
                                         is_shadow_tree_update_scheduled_);
}

void HTMLSelectElement::DidChangeLabel() {
  // UpdateTextStyleAndContent() sets the text at once, which ends an
  // XPathResult, even for the same text.
  GetDocument().IncDOMTreeVersion();
  ScheduleShadowTreeUpdate();
}

void HTMLSelectElement::UpdateUserAgentShadowTree() {
  is_shadow_tree_update_scheduled_ = false;
  if (!IsConnected()) {
    return;
  }
  if (!select_type_->HasCreatedShadowSubtree()) {
    select_type_->CreateShadowSubtree(EnsureUserAgentShadowRoot());
    // Its children are in a slot of it from now on.
    style_invalidation::DidChangeDocument(GetDocument());
    if (!UsesMenuList()) {
      for (HTMLOptionElement& option : GetOptionList()) {
        option.ScheduleShadowTreeUpdate();
      }
    }
  }
  select_type_->UpdateText();
}

void HTMLSelectElement::DidRecalcStyle(const ComputedStyle& style) {
  HTMLFormControlElement::DidRecalcStyle(style);
  if (style.IsEnsuredInDisplayNone()) {
    return;
  }
  // UpdateOptionMutationObservers(), and what MenuListSelectType does for the
  // option that it shows.
  const bool is_base = SupportsBaseAppearance(style.EffectiveAppearance());
  if (was_appearance_base_ == is_base) {
    return;
  }
  was_appearance_base_ = is_base;
  if (!UsesMenuList()) {
    for (HTMLOptionElement& option : GetOptionList()) {
      option.UpdateMutationObserver(/*in_style_recalc=*/true);
    }
    return;
  }
  if (last_on_change_option_) {
    last_on_change_option_->UpdateMutationObserver(/*in_style_recalc=*/true);
  }
}

bool HTMLSelectElement::IsInteractiveContent() const {
  return true;
}

bool HTMLSelectElement::IsLabelable() const {
  return true;
}

std::u16string HTMLSelectElement::IDLExposedAutofillValue() const {
  return ExposedAutofillValue(*this, /*is_hidden_input=*/false);
}

void HTMLSelectElement::SetIDLExposedAutofillValue(
    const std::u16string& value) {
  SetAttributeWithoutValidation(u"autocomplete", value);
}

std::u16string HTMLSelectElement::Type() const {
  return is_multiple_ ? u"select-multiple" : u"select-one";
}

bool HTMLSelectElement::ValueMissing() const {
  if (!FindAttribute(u"required")) {
    return false;
  }

  const int32_t first_selection_index = SelectedIndex();

  // If a non-placeholder label option is selected (firstSelectionIndex > 0),
  // it's not value-missing.
  if (first_selection_index < 0) {
    return true;
  }
  if (first_selection_index) {
    return false;
  }
  // HasPlaceholderLabelOption(): the select element has no placeholder label
  // option if it has an attribute "multiple" specified or a display size of
  // non-1.
  if (IsMultiple() || size() > 1) {
    return false;
  }
  const HeapVector<HTMLElement>& items = GetListItems();
  if (items.empty() || !items[0]->HasHTMLTagName(u"option")) {
    return false;
  }
  return static_cast<HTMLOptionElement*>(items[0])->Value().empty();
}

void HTMLSelectElement::UpdateUsesMenuList() {
  // Choose MenuList or ListBox the same regardless of the platform:
  // <select>                  MenuList (popup)
  // <select size=1>           MenuList (popup)
  // <select multiple size=1>  MenuList (popup)
  // <select multiple>         ListBox  (in-page)
  // <select size=4>           ListBox  (in-page)
  // <select multiple size=4>  ListBox  (in-page)
  if (is_multiple_) {
    // <select multiple> does not use MenuList by default. The author must
    // specify <select multiple size=1> to get MenuList.
    uses_menu_list_ = FindAttribute(u"size") ? size_ == 1 : false;
  } else {
    uses_menu_list_ = size_ <= 1;
  }
}

void HTMLSelectElement::Add(
    const bindings::HTMLOptionElementOrHTMLOptGroupElement& element,
    const std::optional<bindings::HTMLElementOrLong>& before,
    bindings::ExceptionState& exception_state) {
  HTMLElement* element_to_insert = nullptr;
  if (auto* const option = std::get_if<HTMLOptionElement*>(&element)) {
    element_to_insert = *option;
  } else {
    element_to_insert = std::get<HTMLOptGroupElement*>(element);
  }

  Node* before_element = nullptr;
  Node* target_container = this;
  if (before) {
    if (auto* const before_html = std::get_if<HTMLElement*>(&*before)) {
      before_element = *before_html;
    } else {
      before_element =
          Options()->Item(static_cast<uint32_t>(std::get<int32_t>(*before)));
      if (before_element && before_element->ParentNode()) {
        target_container = before_element->ParentNode();
      }
    }
  }

  target_container->InsertBefore(element_to_insert, before_element,
                                 exception_state);
}

void HTMLSelectElement::Remove(int32_t option_index) {
  if (option_index < 0) {
    return;
  }
  if (Element* const option = Item(static_cast<uint32_t>(option_index))) {
    const v8::TryCatch try_catch(v8::Isolate::GetCurrent());
    bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
    option->Remove(exception_state);
  }
}

std::u16string HTMLSelectElement::Value() const {
  if (HTMLOptionElement* const option = SelectedOption()) {
    return option->Value();
  }
  return u"";
}

void HTMLSelectElement::SetValueForBinding(const std::u16string& value) {
  // SelectOptionByValue(): find the option with value() matching the given
  // parameter and make it the current selection.
  HTMLOptionElement* option = nullptr;
  for (HTMLOptionElement& item : GetOptionList()) {
    if (item.Value() == value) {
      option = &item;
      break;
    }
  }
  // SelectOptionByElement().
  SelectOption(option, kDeselectOtherOptionsFlag | kMakeOptionDirtyFlag);
}

void HTMLSelectElement::AttributeChanged(const QualifiedName& name,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  HTMLFormControlElement::AttributeChanged(name, old_value, new_value);
  ParseAttribute(name, new_value);
}

void HTMLSelectElement::AppendToFormData(FormData& form_data) {
  const std::u16string* const name = FindAttribute(u"name");
  if (!name || name->empty()) {
    return;
  }
  for (HTMLOptionElement& option : GetOptionList()) {
    if (option.Selected() && !option.IsDisabledFormControl()) {
      form_data.AppendFromElement(*name, option.Value());
    }
  }
}

void HTMLSelectElement::ResetImpl() {
  for (HTMLOptionElement& option : GetOptionList()) {
    option.SetSelectedState(option.FindAttribute(u"selected") != nullptr);
    option.SetDirty(false);
  }
  ResetToDefaultSelection();
  if (UsesMenuList()) {
    DidChangeLabel();
  }
  ClearUserHasEditedTheField();
}

void HTMLSelectElement::DidCloneAttributes() {
  HTMLFormControlElement::DidCloneAttributes();
  // Blink's CloneAttributesFrom() passes each attribute of the copy through
  // AttributeChanged().
  for (const Attribute& attribute : attributes()) {
    ParseAttribute(attribute.name, &attribute.value);
  }
}

void HTMLSelectElement::ParseAttribute(const QualifiedName& name,
                                       const std::u16string* new_value) {
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"size") {
    const uint32_t old_size = size_;
    size_ = new_value ? ParseHTMLNonNegativeInteger(*new_value).value_or(0) : 0;
    if (size_ != old_size) {
      ChangeRendering();
      // The selection can't change if there are no children; this is a
      // common case during parsing.
      if (FirstChild()) {
        ResetToDefaultSelection();
      }
      ScheduleShadowTreeUpdate();
      select_type_->SaveListboxActiveSelection();
    }
  } else if (name.local_name == u"multiple") {
    ParseMultipleAttribute(new_value);
  }
}

HTMLCollection* HTMLSelectElement::SelectedOptions() {
  if (!selected_options_) {
    selected_options_ =
        HTMLCollection::Create(this, HTMLCollection::Type::kSelectedOptions);
  }
  return selected_options_.Get();
}

HTMLOptionsCollection* HTMLSelectElement::Options() {
  if (!options_) {
    options_ = HTMLOptionsCollection::Create(*this);
  }
  return options_.Get();
}

HTMLOptionElement* HTMLSelectElement::NamedItem(const std::u16string& name) {
  Element* const element = Options()->NamedItem(name);
  return element ? static_cast<HTMLOptionElement*>(element) : nullptr;
}

Element* HTMLSelectElement::Item(uint32_t index) {
  return Options()->Item(index);
}

void HTMLSelectElement::SetOption(uint32_t index,
                                  HTMLOptionElement* option,
                                  bindings::ExceptionState& exception_state) {
  const int64_t diff = static_cast<int64_t>(index) - Length();
  // If we are adding options, we should check |index > maxListItems| first to
  // avoid integer overflow.
  if (index > Length() &&
      (index >= kMaxListItems ||
       GetListItems().size() + static_cast<size_t>(diff) + 1 > kMaxListItems)) {
    AddConsoleWarning(
        GetDocument(),
        "Unable to expand the option list and set an option at index=" +
            base::NumberToString(index) +
            ". The maximum allowed list length is " +
            base::NumberToString(kMaxListItems) + ".");
    return;
  }
  std::optional<bindings::HTMLElementOrLong> before;
  // Out of array bounds? First insert empty dummies.
  if (diff > 0) {
    SetLength(index, exception_state);
    if (exception_state.HadException()) {
      return;
    }
    // Replace an existing entry?
  } else if (diff < 0) {
    if (Element* const before_element = Options()->Item(index + 1)) {
      before = static_cast<HTMLElement*>(before_element);
    }
    Remove(static_cast<int32_t>(index));
  }
  // Finally add the new element.
  Add(option, before, exception_state);
  if (exception_state.HadException()) {
    return;
  }
  if (diff >= 0 && option->Selected()) {
    OptionSelectionStateChanged(option, true);
  }
}

void HTMLSelectElement::SetLength(uint32_t new_len,
                                  bindings::ExceptionState& exception_state) {
  // If we are adding options, we should check |index > maxListItems| first to
  // avoid integer overflow.
  if (new_len > Length() &&
      (new_len > kMaxListItems ||
       GetListItems().size() + new_len - Length() > kMaxListItems)) {
    AddConsoleWarning(GetDocument(),
                      "Unable to expand the option list to length " +
                          base::NumberToString(new_len) +
                          ". The maximum allowed list length is " +
                          base::NumberToString(kMaxListItems) + ".");
    return;
  }
  int64_t diff = static_cast<int64_t>(Length()) - new_len;

  if (diff < 0) {  // Add dummy elements.
    do {
      AppendChild(HTMLOptionElement::Create(GetDocument()), exception_state);
      if (exception_state.HadException()) {
        break;
      }
    } while (++diff);
  } else {
    // Removing children fires synchronous events, which might mutate the DOM
    // further, so we first copy out a list of elements that we intend to
    // remove then attempt to remove them one at a time.
    std::vector<cppgc::Persistent<HTMLOptionElement>> items_to_remove;
    size_t option_index = 0;
    for (HTMLOptionElement& option : GetOptionList()) {
      if (option_index++ >= new_len) {
        items_to_remove.emplace_back(&option);
      }
    }

    for (const cppgc::Persistent<HTMLOptionElement>& item : items_to_remove) {
      if (Node* const parent = item->ParentNode()) {
        parent->RemoveChild(item.Get(), exception_state);
      }
    }
  }
}

HTMLOptionElement* HTMLSelectElement::OptionAtListIndex(
    int32_t list_index) const {
  if (list_index < 0) {
    return nullptr;
  }
  const HeapVector<HTMLElement>& items = GetListItems();
  if (static_cast<size_t>(list_index) >= items.size()) {
    return nullptr;
  }
  HTMLElement* const item = items[list_index];
  return item->HasHTMLTagName(u"option") ? static_cast<HTMLOptionElement*>(item)
                                         : nullptr;
}

const HeapVector<HTMLElement>& HTMLSelectElement::GetListItems() const {
  if (should_recalc_list_items_) {
    RecalcListItems();
  }
  return list_items_;
}

void HTMLSelectElement::InvalidateSelectedItems() {
  if (selected_options_) {
    selected_options_->InvalidateCache();
  }
}

void HTMLSelectElement::SetRecalcListItems() {
  should_recalc_list_items_ = true;
  // Blink keeps the old items until it counts them again; dropping them now
  // lets the nodes that left go.
  list_items_.clear();
  if (options_) {
    options_->InvalidateCache();
  }
  // MaximumOptionWidthMightBeChanged().
  if (UsesMenuList()) {
    if (LayoutObject* const box = GetLayoutObject()) {
      box->SetNeedsLayoutAndIntrinsicWidthsRecalc();
    }
  }
  InvalidateSelectedItems();
}

void HTMLSelectElement::RecalcListItems() const {
  list_items_.clear();

  should_recalc_list_items_ = false;

  const Element* current_ancestor_optgroup = nullptr;

  for (Element* current_element = NextElement(*this, *this, false);
       current_element && list_items_.size() < kMaxListItems;) {
    if (!current_element->IsHTMLElement()) {
      current_element = NextElement(*current_element, *this, false);
      continue;
    }
    auto* const current_html_element =
        static_cast<HTMLElement*>(current_element);

    // If there is a nested <select>, then its descendant <option>s belong to
    // it, not this.
    if (current_html_element->HasHTMLTagName(u"select")) {
      current_element = NextElement(*current_element, *this, true);
      continue;
    }

    bool skip_children = false;
    // If the parser is allowed to have more than just <option>s and
    // <optgroup>s, then we need to iterate over all descendants.
    if (current_html_element->HasHTMLTagName(u"optgroup")) {
      if (current_ancestor_optgroup) {
        // For compat, don't look at descendants of a nested <optgroup>.
        skip_children = true;
      } else {
        current_ancestor_optgroup = current_html_element;
        list_items_.push_back(current_html_element);
      }
    } else if (ShouldIgnoreDescendantsForElementTraversals(
                   *current_html_element)) {
      skip_children = true;
    }

    if (current_html_element->HasHTMLTagName(u"hr") ||
        current_html_element->HasHTMLTagName(u"option")) {
      list_items_.push_back(current_html_element);
    }

    if (current_ancestor_optgroup) {
      // In order to keep current_ancestor_optgroup up to date, try traversing
      // to the next element within it. If we can't, then we have reached the
      // end of the optgroup and should set it to nullptr.
      Element* const next_within_optgroup = NextElement(
          *current_element, *current_ancestor_optgroup, skip_children);
      if (!next_within_optgroup) {
        current_ancestor_optgroup = nullptr;
        current_element = NextElement(*current_element, *this, skip_children);
      } else {
        current_element = next_within_optgroup;
      }
    } else {
      current_element = NextElement(*current_element, *this, skip_children);
    }
  }
}

void HTMLSelectElement::ResetToDefaultSelection(ResetReason reason) {
  // https://html.spec.whatwg.org/C/#ask-for-a-reset
  if (IsMultiple()) {
    return;
  }
  HTMLOptionElement* first_enabled_option = nullptr;
  HTMLOptionElement* last_selected_option = nullptr;
  // We can't use HTMLSelectElement::options here because this function is
  // called in Node::insertedInto and Node::removedFrom before invalidating
  // node collections.
  for (HTMLOptionElement& option : GetOptionList()) {
    if (option.Selected()) {
      if (last_selected_option) {
        last_selected_option->SetSelectedState(false);
      }
      last_selected_option = &option;
    }
    if (!first_enabled_option && !option.IsDisabledFormControl()) {
      first_enabled_option = &option;
      if (reason == kResetReasonSelectedOptionRemoved) {
        // There must be no selected OPTIONs.
        break;
      }
    }
  }
  if (!last_selected_option && size_ <= 1 &&
      (!first_enabled_option ||
       (first_enabled_option && !first_enabled_option->Selected()))) {
    SelectOptionFlags flags = 0;
    if (reason == kResetReasonSelectedOptionRemoved) {
      flags = kDontUpdateSelectedcontentFlag;
    } else if (reason == kResetReasonOptionInsertedOrRemoved) {
      flags = kDeselectOtherOptionsFlag | kDontUpdateSelectedcontentFlag;
    } else {
      flags = kDeselectOtherOptionsFlag;
    }
    SelectOption(first_enabled_option, flags);
    last_selected_option = first_enabled_option;
  }
  last_on_change_option_ = last_selected_option;
}

HTMLOptionElement* HTMLSelectElement::SelectedOption() const {
  for (HTMLOptionElement& option : GetOptionList()) {
    if (option.Selected()) {
      return &option;
    }
  }
  return nullptr;
}

int32_t HTMLSelectElement::SelectedIndex() const {
  int32_t index = 0;

  // Return the number of the first option selected.
  for (HTMLOptionElement& option : GetOptionList()) {
    if (option.Selected()) {
      return index;
    }
    ++index;
  }

  return -1;
}

void HTMLSelectElement::SetSelectedIndex(int32_t index) {
  Element* const option =
      index < 0 ? nullptr : Item(static_cast<uint32_t>(index));
  SelectOption(static_cast<HTMLOptionElement*>(option),
               kDeselectOtherOptionsFlag | kMakeOptionDirtyFlag);
}

void HTMLSelectElement::OptionSelectionStateChanged(HTMLOptionElement* option,
                                                    bool option_is_selected) {
  if (option_is_selected) {
    SelectOption(option, IsMultiple() ? 0 : kDeselectOtherOptionsFlag);
  } else if (!UsesMenuList() || IsMultiple()) {
    SelectOption(nullptr, IsMultiple() ? 0 : kDeselectOtherOptionsFlag);
  } else {
    ResetToDefaultSelection();
  }
}

void HTMLSelectElement::OptionInserted(HTMLOptionElement& option,
                                       bool option_is_selected) {
  SetRecalcListItems();
  if (option_is_selected) {
    SelectOption(&option, kDontUpdateSelectedcontentFlag |
                              (IsMultiple() ? 0 : kDeselectOtherOptionsFlag));
  } else if (!last_on_change_option_) {
    // The newly added option is not selected and we do not already have a
    // selected option. We should re-run the selection algorithm if there is a
    // chance that the newly added option can become the selected option.
    // However, we should not re-run the algorithm if either of these is true:
    //
    // 1. The new option is disabled because disabled options can never be
    // selected.
    // 2. The size attribute is greater than 1 because the HTML spec does not
    // mention a default value for that case.
    //
    // https://html.spec.whatwg.org/multipage/form-elements.html#selectedness-setting-algorithm
    if (size_ <= 1 && !option.IsDisabledFormControl()) {
      ResetToDefaultSelection(kResetReasonOptionInsertedOrRemoved);
    }
  }
  select_type_->ClearLastOnChangeSelection();
}

void HTMLSelectElement::OptionRemoved(HTMLOptionElement& option) {
  SetRecalcListItems();

  if (option.Selected() && !descendant_selectedcontents_.empty()) {
    EnqueueAgentMicrotask(
        GetDocument(), base::BindOnce(
                           [](cppgc::WeakPersistent<HTMLSelectElement> self) {
                             if (self) {
                               self->UpdateAllSelectedcontents();
                             }
                           },
                           cppgc::WeakPersistent<HTMLSelectElement>(this)));
  }

  if (!IsMultiple()) {
    if (option.Selected()) {
      ResetToDefaultSelection(kResetReasonSelectedOptionRemoved);
    } else if (!last_on_change_option_) {
      ResetToDefaultSelection(kResetReasonOptionInsertedOrRemoved);
    }
  }
  // As in Chrome, a drop-down that takes several options goes on showing the
  // text for those that were chosen until then.
  if (last_on_change_option_ == &option) {
    last_on_change_option_ = nullptr;
  }
  select_type_->OptionRemoved(option);
  select_type_->ClearLastOnChangeSelection();
}

void HTMLSelectElement::OptGroupInsertedOrRemoved(
    HTMLOptGroupElement& optgroup) {
  SetRecalcListItems();
  select_type_->ClearLastOnChangeSelection();
}

void HTMLSelectElement::HrInsertedOrRemoved(HTMLHRElement& hr) {
  SetRecalcListItems();
  select_type_->ClearLastOnChangeSelection();
}

// TODO(tkent): This function is not efficient.  It contains multiple O(N)
// operations. crbug.com/577989.
HTMLOptionElement* HTMLSelectElement::LastSelectedOption() const {
  const HeapVector<HTMLElement>& items = GetListItems();
  for (size_t i = items.size(); i;) {
    HTMLOptionElement* const option =
        OptionAtListIndex(static_cast<int32_t>(--i));
    if (option && option->Selected()) {
      return option;
    }
  }
  return nullptr;
}

uint32_t HTMLSelectElement::ListBoxSize() const {
  DCHECK(!UsesMenuList());
  return size_ >= 1 ? size_ : kDefaultListBoxSize;
}

int32_t HTMLSelectElement::IndexOfSelectedOption() const {
  const int32_t count = OptionCount();
  for (int32_t index = 0; index < count; ++index) {
    const HTMLOptionElement* const option = OptionAtListIndex(index);
    if (option && option->Selected()) {
      return index;
    }
  }
  return -1;
}

int32_t HTMLSelectElement::OptionCount() const {
  return static_cast<int32_t>(GetListItems().size());
}

std::u16string HTMLSelectElement::OptionAtIndex(int32_t index) const {
  const HTMLOptionElement* const option = OptionAtListIndex(index);
  return option && !option->IsDisabledFormControl() ? option->DisplayLabel()
                                                    : std::u16string();
}

void HTMLSelectElement::DispatchFocusEvent(
    Element* old_focused_element,
    FocusType type,
    InputDeviceCapabilities* source_capabilities) {
  // Save the selection so it can be compared to the new selection when
  // dispatching change events during blur event dispatch.
  if (UsesMenuList()) {
    select_type_->SaveLastSelection();
  }
  HTMLFormControlElement::DispatchFocusEvent(old_focused_element, type,
                                             source_capabilities);
}

void HTMLSelectElement::DispatchBlurEvent(
    Element* new_focused_element,
    FocusType type,
    InputDeviceCapabilities* source_capabilities) {
  type_ahead_.ResetSession();
  // The events of the change may give the select another type.
  const cppgc::Persistent<SelectType> select_type(select_type_.Get());
  select_type->DidBlur();
  HTMLFormControlElement::DispatchBlurEvent(new_focused_element, type,
                                            source_capabilities);
}

void HTMLSelectElement::DefaultEventHandler(Event& event) {
  KeyboardEvent* const keyboard_event =
      event.IsKeyboardEvent() ? static_cast<KeyboardEvent*>(&event) : nullptr;
  // An author event handler may have set display to some element to none.
  // Blink has the boxes of its last frame here, where a Page may have none.
  if (keyboard_event) {
    GetDocument().UpdateStyleAndLayoutTree();
  }
  if (!GetLayoutObject()) {
    return;
  }

  if (event.Type() == u"click" || event.Type() == u"change" ||
      event.Type() == u"keydown") {
    SetUserHasEditedTheField();
  }

  if (IsDisabledFormControl()) {
    HTMLFormControlElement::DefaultEventHandler(event);
    return;
  }

  // The events of a change may give the select another type.
  const cppgc::Persistent<SelectType> select_type(select_type_.Get());
  if (select_type->DefaultEventHandler(event)) {
    event.SetDefaultHandled();
    return;
  }

  if (keyboard_event && TypeAhead::ShouldHandleKeyboardEvent(*keyboard_event)) {
    TypeAheadFind(*keyboard_event);
    event.SetDefaultHandled();
    return;
  }
  HTMLFormControlElement::DefaultEventHandler(event);
}

void HTMLSelectElement::TypeAheadFind(const KeyboardEvent& event) {
  const int32_t index = type_ahead_.HandleEvent(event, *this);
  if (index < 0) {
    return;
  }
  SelectOption(OptionAtListIndex(index), kDeselectOtherOptionsFlag |
                                             kMakeOptionDirtyFlag |
                                             kDispatchInputAndChangeEventFlag);
  const cppgc::Persistent<SelectType> select_type(select_type_.Get());
  select_type->ListBoxOnChange();
}

void HTMLSelectElement::SelectAll() {
  // Its events' listeners may give the select another kind.
  const cppgc::Persistent<SelectType> select_type(select_type_.Get());
  select_type->SelectAll();
}

void HTMLSelectElement::SelectOptionByAccessKey(HTMLOptionElement* option) {
  // First bring into focus the list box.
  if (!IsFocused()) {
    AccessKeyAction();
  }

  if (!option || option->OwnerSelectElement() != this) {
    return;
  }
  // Blink's EventQueueScope holds the events back until the option is dirty,
  // which nothing before them reads.
  option->SetDirty(true);
  // If this index is already selected, unselect. otherwise update the
  // selected index.
  const SelectOptionFlags flags =
      kDispatchInputAndChangeEventFlag |
      (IsMultiple() ? 0 : kDeselectOtherOptionsFlag);
  if (option->Selected()) {
    if (UsesMenuList()) {
      SelectOption(nullptr, flags);
    } else {
      option->SetSelectedState(false);
    }
  } else {
    SelectOption(option, flags);
  }

  const cppgc::Persistent<SelectType> select_type(select_type_.Get());
  select_type->SetListBoxActiveSelection(option);
  select_type->ListBoxOnChange();
}

void HTMLSelectElement::SelectOption(HTMLOptionElement* element,
                                     SelectOptionFlags flags) {
  if (element) {
    // Blink's order: the option's own mutation observer is updated after
    // DidSelectOption(), once last_on_change_option_ is the new option.
    element->SetSelectedState(true, /*skip_mutation_observer_update=*/true);
    if (flags & kMakeOptionDirtyFlag) {
      element->SetDirty(true);
    }
  }

  // DeselectItemsWithoutValidation() is O(N).
  if (flags & kDeselectOtherOptionsFlag) {
    DeselectItemsWithoutValidation(element);
  }

  if (!(flags & kDontUpdateSelectedcontentFlag)) {
    if (IsMultiple()) {
      UpdateAllSelectedcontentsMultiple();
    } else {
      UpdateAllSelectedcontentsSingle(element);
    }
  }

  select_type_->DidSelectOption(element, flags);

  if (element) {
    element->UpdateMutationObserver(/*in_style_recalc=*/false);
  }
}

// Returns true if selection state of any OPTIONs is changed.
bool HTMLSelectElement::DeselectItemsWithoutValidation(
    HTMLOptionElement* exclude_element) {
  if (!IsMultiple() && UsesMenuList() && last_on_change_option_ &&
      last_on_change_option_ != exclude_element) {
    last_on_change_option_->SetSelectedState(false);
    return true;
  }
  bool did_update_selection = false;
  for (HTMLOptionElement& option : GetOptionList()) {
    if (&option == exclude_element) {
      continue;
    }
    if (!option.OwnerSelectElement()) {
      continue;
    }
    if (option.Selected()) {
      did_update_selection = true;
    }
    option.SetSelectedState(false);
  }
  return did_update_selection;
}

void HTMLSelectElement::ParseMultipleAttribute(const std::u16string* value) {
  const bool old_multiple = is_multiple_;
  HTMLOptionElement* const old_selected_option = SelectedOption();
  is_multiple_ = value;
  ChangeRendering();
  // Restore selectedIndex after changing the multiple flag to preserve
  // selection as single-line and multi-line has different defaults.
  if (old_multiple != is_multiple_) {
    // Preserving the first selection is compatible with Firefox and
    // WebKit. However Edge seems to "ask for a reset" simply.  As of 2016
    // March, the HTML specification says nothing about this.
    if (old_selected_option) {
      // Clear last_on_change_option_ in order to disable an optimization in
      // DeselectItemsWithoutValidation().
      last_on_change_option_ = nullptr;
      SelectOption(old_selected_option, kDeselectOtherOptionsFlag);
    } else {
      ResetToDefaultSelection();
    }
  }
  ScheduleShadowTreeUpdate();
}

int32_t HTMLSelectElement::ListIndexForOption(
    const HTMLOptionElement& option) const {
  const HeapVector<HTMLElement>& items = GetListItems();
  for (size_t i = 0; i < items.size(); ++i) {
    if (items[i] == &option) {
      return static_cast<int32_t>(i);
    }
  }
  return -1;
}

void HTMLSelectElement::ChildrenChanged(ChildrenChangeType type,
                                        Node& child,
                                        bool by_parser) {
  HTMLFormControlElement::ChildrenChanged(type, child, by_parser);
  if (child.IsElementNode() &&
      static_cast<Element&>(child).HasHTMLTagName(u"button")) {
    had_slotted_button_ = HasSlottedButton();
  }
  if (type == ChildrenChangeType::kElementRemoved &&
      static_cast<Element&>(child).HasHTMLTagName(u"option")) {
    auto& option = static_cast<HTMLOptionElement&>(child);
    if (IsRemovingAllChildren()) {
      // Blink takes out all of the children before its ChildrenChanged() of
      // kAllChildrenRemoved calls OptionRemoved for each option child, which
      // none of the others is left to replace.
      options_removed_with_all_children_.push_back(&option);
    } else {
      // OptionRemoved is normally called in HTMLOptionElement::RemovedFrom,
      // but as a direct child we call OptionRemoved here in order to avoid
      // https://issues.chromium.org/issues/444330901
      OptionRemoved(option);
    }
  }
  if (IsRemovingAllChildren() && !FirstChild()) {
    // kAllChildrenRemoved.
    for (HTMLOptionElement* const option :
         options_removed_with_all_children_.ToVector()) {
      OptionRemoved(*option);
    }
    options_removed_with_all_children_.clear();
  }
  // As ManuallyAssignSlots() does once a button that a menu list may show in
  // place of its option becomes its first element or no longer is that. An
  // option that has left is no longer this one's by then and keeps its
  // observer.
  if (last_on_change_option_ && child.IsElementNode() &&
      !(IsRemovingAllChildren() && FirstChild())) {
    last_on_change_option_->UpdateMutationObserver(/*in_style_recalc=*/true);
  }
}

uint32_t HTMLSelectElement::Length() {
  // GetOptionList().size(), which the options collection counts once until
  // the tree changes, as the indexed getter reads it on each index.
  return Options()->Length();
}

void HTMLSelectElement::AnonymousIndexedSetter(
    uint32_t index,
    HTMLOptionElement* value,
    bindings::ExceptionState& exception_state) {
  if (!value) {  // undefined or null
    Remove(static_cast<int32_t>(index));
    return;
  }
  SetOption(index, value, exception_state);
}

void HTMLSelectElement::UpdateAllSelectedcontents() {
  if (IsMultiple()) {
    UpdateAllSelectedcontentsMultiple();
  } else if (!descendant_selectedcontents_.empty()) {
    // Calling SelectedOption may be expensive, so we should avoid doing it
    // unless there are actually any selectedcontent elements to update. Using
    // last_on_change_option_ would probably be better, but I'm not sure if it's
    // guaranteed to be up to date here.
    UpdateAllSelectedcontentsSingle(SelectedOption());
  }
}

void HTMLSelectElement::SelectedContentElementInserted(
    HTMLSelectedContentElement* inserted_selectedcontent) {
  // TreeOrderedList::Add(): after the last one that it follows.
  size_t index = descendant_selectedcontents_.size();
  while (index > 0 && !FollowsWithinSelect(
                          *inserted_selectedcontent,
                          *descendant_selectedcontents_[index - 1], *this)) {
    --index;
  }
  descendant_selectedcontents_.insert(index, inserted_selectedcontent);
}

void HTMLSelectElement::SelectedContentElementRemoved(
    HTMLSelectedContentElement* removed_selectedcontent) {
  descendant_selectedcontents_.EraseIf(
      [removed_selectedcontent](const HTMLSelectedContentElement* item) {
        return item == removed_selectedcontent;
      });
}

bool HTMLSelectElement::HasDescendantSelectedcontentElements() const {
  return !descendant_selectedcontents_.empty();
}

void HTMLSelectElement::UpdateAllSelectedcontentsSingle(
    HTMLOptionElement* selected_option) {
  CHECK(!IsMultiple());
  // SelectedOption() can be slow, so callers are required to pass it in, and
  // we have a DCHECK() that they did so correctly.
  DCHECK_EQ(selected_option, SelectedOption());

  // Blink's VectorOf<HTMLSelectedContentElement>, which keeps each alive
  // while copying into one runs a script that removes another.
  std::vector<cppgc::Persistent<HTMLSelectedContentElement>>
      enabled_selectedcontents;
  for (HTMLSelectedContentElement* selectedcontent :
       descendant_selectedcontents_.ToVector()) {
    if (!selectedcontent->IsDisabled()) {
      enabled_selectedcontents.emplace_back(selectedcontent);
    }
  }
  for (const cppgc::Persistent<HTMLSelectedContentElement>& selectedcontent :
       enabled_selectedcontents) {
    selectedcontent->CloneContentsFromOptionElement(selected_option);
  }
}

void HTMLSelectElement::UpdateAllSelectedcontentsMultiple() {
  CHECK(IsMultiple());
  // SelectedcontentMultiple is experimental in Chrome 157.
}

void HTMLSelectElement::UpdateIndividualSelectedcontent(
    HTMLSelectedContentElement& selectedcontent) {
  if (IsMultiple()) {
    // SelectedcontentMultiple is experimental in Chrome 157.
    return;
  }
  selectedcontent.CloneContentsFromOptionElement(SelectedOption());
}

// static
void HTMLSelectElement::EnqueueAgentMicrotask(Document& document,
                                              base::OnceClosure task) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  v8::Local<v8::Context> context;
  Window* const window = document.ContextWindow();
  if (!window ||
      !ExecutionContext::V8ContextOf(isolate, window).ToLocal(&context)) {
    context = isolate->GetCurrentContext();
  }
  if (context.IsEmpty()) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  EnqueueMicrotask(isolate, std::move(task));
}

void HTMLSelectElement::ShowPicker(bindings::ExceptionState& exception_state) {
  Document& document = GetDocument();
  const Window* const frame = document.DefaultView();
  // In cross-origin iframes it should throw a "SecurityError" DOMException
  if (frame && frame->IsCrossOriginToTop()) {
    exception_state.ThrowDOMException(
        "SecurityError", "showPicker() called from cross-origin iframe.");
    return;
  }

  if (IsDisabledFormControl()) {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "showPicker() cannot "
                                      "be used on immutable controls.");
    return;
  }

  Frame* const activated = document.GetFrame();
  if (!activated || !activated->HasTransientUserActivation()) {
    exception_state.ThrowDOMException("NotAllowedError",
                                      "showPicker() requires user activation.");
    return;
  }

  document.UpdateStyleAndLayout();
  const LayoutObject* const layout_object = GetLayoutObject();
  if (!layout_object || !layout_object->IsBox()) {
    exception_state.ThrowDOMException(
        "NotSupportedError", "showPicker() requires the select is rendered.");
    return;
  }

  // A Page has no pickers, so this opens none.
  activated->ConsumeTransientUserActivation();
}

void HTMLSelectElement::ChangeRendering() {
  const bool old_uses_menu_list = UsesMenuList();
  UpdateUsesMenuList();
  if (UsesMenuList() != old_uses_menu_list) {
    select_type_ = SelectType::Create(*this);
    if (ShadowRoot* const shadow_root = UserAgentShadowRoot()) {
      shadow_root->RemoveChildren();
    }
    was_appearance_base_.reset();
    // The parts of the new tree have no style yet, so theirs goes by the button
    // that is there now.
    had_slotted_button_ = HasSlottedButton();
    ScheduleShadowTreeUpdate();
  }
  // How many rows it shows, or how many options it takes, is another too.
  SetNeedsNewBoxes();
}

// static
HTMLSelectElement::SelectOptgroupDatalist
HTMLSelectElement::WalkAncestorsForRelatedParts(const Element& element) {
  HTMLOptGroupElement* ancestor_optgroup = nullptr;
  for (Node* ancestor = element.ParentNode(); ancestor;
       ancestor = ancestor->ParentNode()) {
    if (!ancestor->IsElementNode()) {
      continue;
    }
    auto* const ancestor_element = static_cast<Element*>(ancestor);
    if (ancestor_element->HasHTMLTagName(u"option")) {
      // Elements nested inside of an <option> are not associated with the
      // <select>.
      return {.optgroup = ancestor_optgroup};
    } else if (ancestor_element->HasHTMLTagName(u"optgroup")) {
      if (ancestor_optgroup || element.HasHTMLTagName(u"optgroup")) {
        // Doubly-nested <optgroup>s and their descendants are not <select>
        // associated.
        return {.optgroup = ancestor_optgroup};
      }
      ancestor_optgroup = static_cast<HTMLOptGroupElement*>(ancestor_element);
    } else if (ancestor_element->HasHTMLTagName(u"hr")) {
      // Descendants of <hr> elements are not <select> associated.
      return {.optgroup = ancestor_optgroup};
    } else if (ancestor_element->HasHTMLTagName(u"datalist")) {
      // Descendants of <datalist> elements are not <select> associated.
      return {.optgroup = ancestor_optgroup};
    } else if (ancestor_element->HasHTMLTagName(u"select")) {
      return {.select = static_cast<HTMLSelectElement*>(ancestor_element),
              .optgroup = ancestor_optgroup};
    }
  }
  return {.optgroup = ancestor_optgroup};
}

bool HTMLSelectElement::ShouldIgnoreDescendantsForElementTraversals(
    const Element& element) const {
  if (element.HasHTMLTagName(u"datalist") ||
      element.HasHTMLTagName(u"select") || element.HasHTMLTagName(u"option") ||
      element.HasHTMLTagName(u"hr")) {
    return true;
  }

  if (element.HasHTMLTagName(u"optgroup")) {
    // optgroup->OwnerElement() might be null because this method may
    // be called before InsertedInto is called on the optgroup.
    const auto& optgroup = static_cast<const HTMLOptGroupElement&>(element);
    return !(optgroup.OwnerSelectElement() == this ||
             HTMLSelectElement::WalkAncestorsForRelatedParts(optgroup).select ==
                 this);
  }

  return false;
}

std::u16string HTMLSelectElement::ValidationMessage() const {
  if (!WillValidate()) {
    return std::u16string();
  }
  if (CustomError()) {
    return CustomValidationMessage();
  }
  if (ValueMissing()) {
    return Locale::DefaultLocale().QueryString(
        Locale::StringId::kValueMissingSelect);
  }
  return std::u16string();
}

}  // namespace mitto
