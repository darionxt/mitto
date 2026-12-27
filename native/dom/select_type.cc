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
// Upstream: third_party/blink/renderer/core/html/forms/select_type.cc

#include "mitto/dom/select_type.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event.h"
#include "mitto/dom/focus_params.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/keyboard_event.h"
#include "mitto/dom/menu_list_inner_element.h"
#include "mitto/dom/shadow_element_utils.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text.h"
#include "mitto/dom/web_input_event.h"
#include "mitto/dom/xpath_util.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/writing_mode_utils.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// The option that `item`, of a select's list items, is, or null.
HTMLOptionElement* AsOption(HTMLElement& item) {
  return item.HasHTMLTagName(u"option") ? static_cast<HTMLOptionElement*>(&item)
                                        : nullptr;
}

// String::StripWhiteSpace().
std::u16string StripWhiteSpace(std::u16string_view text) {
  while (!text.empty() && xpath::IsSpaceOrNewline(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && xpath::IsSpaceOrNewline(text.back())) {
    text.remove_suffix(1);
  }
  return std::u16string(text);
}

const KeyboardEvent* AsKeyboardEvent(const Event& event) {
  return event.IsKeyboardEvent() ? static_cast<const KeyboardEvent*>(&event)
                                 : nullptr;
}

}  // namespace

class MenuListSelectType final : public SelectType {
 public:
  explicit MenuListSelectType(HTMLSelectElement& select);

  void Trace(cppgc::Visitor* visitor) const override;

  void DidSelectOption(HTMLOptionElement* element,
                       HTMLSelectElement::SelectOptionFlags flags) override;
  bool DefaultEventHandler(Event& event) override;
  // We only need to fire change events here for menu lists, because we fire
  // change events for list boxes whenever the selection change is actually
  // made.  This matches other browsers' behavior.
  void DidBlur() override { DispatchEventsIfSelectedOptionChanged(); }
  void SaveLastSelection() override {
    select_->last_on_change_option_ = select_->SelectedOption();
  }
  void CreateShadowSubtree(ShadowRoot& root) override;
  HTMLSlotElement* SlotFor(const Node& child) const override;
  void UpdateText() override;
  Element* InnerElement() const override;
  Element* PopoverPickerElement() const override;

 private:
  // UpdateTextStyleInternal(): what the inner element shows.
  std::u16string LabelText() const;
  bool HandlePopupOpenKeyboardEvent();
  void DispatchEventsIfSelectedOptionChanged();
  void DispatchInputAndChangeEvents();

  cppgc::Member<MenuListInnerElement> inner_element_;
  cppgc::Member<HTMLSlotElement> button_slot_;
  cppgc::Member<HTMLDivElement> popover_;
};

MenuListSelectType::MenuListSelectType(HTMLSelectElement& select)
    : SelectType(select) {}

void MenuListSelectType::Trace(cppgc::Visitor* visitor) const {
  SelectType::Trace(visitor);
  visitor->Trace(inner_element_);
  visitor->Trace(button_slot_);
  visitor->Trace(popover_);
}

void MenuListSelectType::CreateShadowSubtree(ShadowRoot& root) {
  Document& document = select_->GetDocument();
  inner_element_ = MenuListInnerElement::Create(document);
  inner_element_->SetAttributeWithoutValidation(u"aria-hidden", u"true");
  inner_element_->SetShadowPseudoId(kPseudoSelectInnerElement);
  // Make sure InnerElement() always has a Text node.
  inner_element_->ParserAppendChild(document.CreateTextNode(u""));
  root.ParserAppendChild(inner_element_.Get());

  button_slot_ = HTMLSlotElement::Create(document);
  button_slot_->SetShadowPseudoId(kPseudoSelectButtonSlot);
  root.ParserAppendChild(button_slot_.Get());

  popover_ = HTMLDivElement::Create(document);
  popover_->SetShadowPseudoId(kPseudoPickerSelect);
  popover_->SetAttributeWithoutValidation(u"popover", u"auto");
  popover_->ParserAppendChild(&CreateOptionSlot());
  root.ParserAppendChild(popover_.Get());
}

HTMLSlotElement* MenuListSelectType::SlotFor(const Node& child) const {
  // The first element child, if it is a button, is what the select shows.
  return child.IsElementNode() &&
                 static_cast<const Element&>(child).HasHTMLTagName(u"button") &&
                 select_->FirstElementChild() == &child
             ? button_slot_.Get()
             : option_slot();
}

std::u16string MenuListSelectType::LabelText() const {
  const HTMLOptionElement* option = select_->last_on_change_option_;
  if (select_->IsMultiple()) {
    uint32_t selected_count = 0;
    for (const HTMLOptionElement& item : select_->GetOptionList()) {
      if (item.Selected() && ++selected_count == 1) {
        option = &item;
      }
    }
    if (selected_count != 1) {
      return select_->MultipleOptionsSelectedText(selected_count);
    }
  }
  // Blink puts four spaces before the label of an option in an optgroup, and
  // takes them off again here.
  return option ? StripWhiteSpace(option->DisplayLabel()) : std::u16string();
}

void MenuListSelectType::UpdateText() {
  if (!inner_element_) {
    return;
  }
  const std::u16string text = LabelText();
  auto& text_node = static_cast<Text&>(*inner_element_->FirstChild());
  if (text_node.Data() != text) {
    text_node.SetData(text);
  }
}

Element* MenuListSelectType::InnerElement() const {
  return inner_element_.Get();
}

Element* MenuListSelectType::PopoverPickerElement() const {
  return popover_.Get();
}

void MenuListSelectType::DidSelectOption(
    HTMLOptionElement* element,
    HTMLSelectElement::SelectOptionFlags flags) {
  // Need to update last_on_change_option_ before UpdateFromElement().
  const bool should_dispatch_events =
      (flags & HTMLSelectElement::kDispatchInputAndChangeEventFlag) &&
      select_->last_on_change_option_ != element;
  select_->last_on_change_option_ = element;
  select_->ScheduleShadowTreeUpdate();
  if (should_dispatch_events) {
    DispatchInputAndChangeEvents();
  }
}

bool MenuListSelectType::DefaultEventHandler(Event& event) {
  const KeyboardEvent* const key_event = AsKeyboardEvent(event);
  if (!key_event) {
    return false;
  }

  if (event.Type() == u"keydown") {
    const std::u16string& key = key_event->Key();
    // ShouldOpenPopupForKeyDownEvent() with the theme of Windows, whose arrow
    // keys alone open no popup.
    if (((key == u"ArrowDown" || key == u"ArrowUp") && key_event->AltKey()) ||
        (!key_event->AltKey() && !key_event->CtrlKey() && key == u"F4")) {
      return HandlePopupOpenKeyboardEvent();
    }

    constexpr int kIgnoreModifiers =
        WebInputEvent::kShiftKey | WebInputEvent::kControlKey |
        WebInputEvent::kAltKey | WebInputEvent::kMetaKey;
    if (key_event->GetModifiers() & kIgnoreModifiers) {
      return false;
    }
    // PickerIsPopover(): the keys go from option to option in the picker of a
    // select of several, which a Page can't open, and leave a closed one as it
    // is.
    if (select_->IsMultiple()) {
      return false;
    }

    bool handled = true;
    HTMLOptionElement* option = select_->SelectedOption();
    const int32_t list_index = option ? option->ListIndex() : -1;

    if (key == u"ArrowDown" || key == u"ArrowRight") {
      option = NextValidOption(list_index, kSkipForwards, 1);
    } else if (key == u"ArrowUp" || key == u"ArrowLeft") {
      option = NextValidOption(list_index, kSkipBackwards, 1);
    } else if (key == u"PageDown") {
      option = NextValidOption(list_index, kSkipForwards, 3);
    } else if (key == u"PageUp") {
      option = NextValidOption(list_index, kSkipBackwards, 3);
    } else if (key == u"Home") {
      option = FirstSelectableOption();
    } else if (key == u"End") {
      option = LastSelectableOption();
    } else {
      handled = false;
    }

    if (handled && option) {
      select_->SelectOption(
          option, HTMLSelectElement::kDeselectOtherOptionsFlag |
                      HTMLSelectElement::kMakeOptionDirtyFlag |
                      HTMLSelectElement::kDispatchInputAndChangeEventFlag);
    }
    return handled;
  }

  if (event.Type() == u"keypress") {
    // ShouldOpenPopupForKeyPressEvent() with the theme of Windows, whose Enter
    // opens the popup and so submits no form.
    const int32_t key_code = key_event->KeyCode();
    if ((key_code == ' ' &&
         !select_->type_ahead_.HasActiveSession(*key_event)) ||
        key_code == '\r') {
      return HandlePopupOpenKeyboardEvent();
    }
  }
  return false;
}

// A Page has no popup to show, so the keys after it stay with the select.
bool MenuListSelectType::HandlePopupOpenKeyboardEvent() {
  const cppgc::Persistent<HTMLSelectElement> select(select_.Get());
  select->Focus(FocusParams(FocusTrigger::kUserGesture));
  // Calling focus() may cause us to lose our LayoutObject. Return true so
  // that our caller doesn't process the event further, but don't set
  // the event as handled.
  if (!select->GetLayoutObject() || select->select_type_ != this ||
      select->IsDisabledFormControl()) {
    return false;
  }
  // Save the selection so it can be compared to the new selection when
  // dispatching change events during SelectOption.
  SaveLastSelection();
  return true;
}

void MenuListSelectType::DispatchEventsIfSelectedOptionChanged() {
  HTMLOptionElement* const selected_option = select_->SelectedOption();
  if (select_->last_on_change_option_ != selected_option) {
    select_->last_on_change_option_ = selected_option;
    DispatchInputAndChangeEvents();
  }
}

// Their listeners may give the select another type.
void MenuListSelectType::DispatchInputAndChangeEvents() {
  const cppgc::Persistent<HTMLSelectElement> select(select_.Get());
  select->DispatchInputEvent();
  select->DispatchChangeEvent();
}

class ListBoxSelectType final : public SelectType {
 public:
  explicit ListBoxSelectType(HTMLSelectElement& select) : SelectType(select) {}

  void Trace(cppgc::Visitor* visitor) const override {
    SelectType::Trace(visitor);
    visitor->Trace(active_selection_anchor_);
    visitor->Trace(active_selection_end_);
  }

  void DidSelectOption(HTMLOptionElement* element,
                       HTMLSelectElement::SelectOptionFlags flags) override;
  bool DefaultEventHandler(Event& event) override;
  void OptionRemoved(HTMLOptionElement& option) override;
  void DidBlur() override { ClearLastOnChangeSelection(); }
  void SaveLastSelection() override;
  void SaveListboxActiveSelection() override;
  void ListBoxOnChange() override;
  void ClearLastOnChangeSelection() override {
    last_on_change_selection_.clear();
  }
  void SetListBoxActiveSelection(HTMLOptionElement* option) override {
    SetActiveSelectionAnchor(option);
    SetActiveSelectionEnd(option);
  }
  void SelectAll() override;
  void CreateShadowSubtree(ShadowRoot& root) override;
  HTMLSlotElement* SlotFor(const Node& child) const override;

 private:
  bool HandleKeydownEvent(const KeyboardEvent& event);
  bool HandleKeypressEvent(Event& event, int32_t key_code);
  HTMLOptionElement* NextSelectableOptionPageAway(
      HTMLOptionElement* start_option,
      SkipDirection direction) const;
  // Update :-internal-multi-select-focus state of selected OPTIONs.
  void UpdateMultiSelectFocus();
  void ToggleSelection(HTMLOptionElement& option);
  void UpdateListBoxSelection(bool deselect_other_options);
  void SetActiveSelectionAnchor(HTMLOptionElement* option) {
    active_selection_anchor_ = option;
    SaveListboxActiveSelection();
  }
  void SetActiveSelectionEnd(HTMLOptionElement* option) {
    active_selection_end_ = option;
  }

  std::vector<bool> cached_state_for_active_selection_;
  std::vector<bool> last_on_change_selection_;
  cppgc::Member<HTMLOptionElement> active_selection_anchor_;
  cppgc::Member<HTMLOptionElement> active_selection_end_;
  bool is_in_non_contiguous_selection_ = false;
  bool active_selection_state_ = false;
};

void ListBoxSelectType::CreateShadowSubtree(ShadowRoot& root) {
  root.ParserAppendChild(&CreateOptionSlot());
}

HTMLSlotElement* ListBoxSelectType::SlotFor(const Node& child) const {
  // CanAssignToCustomizableSelectSlot().
  if (!child.IsElementNode()) {
    return nullptr;
  }
  const auto& element = static_cast<const Element&>(child);
  return element.HasHTMLTagName(u"option") ||
                 element.HasHTMLTagName(u"optgroup") ||
                 element.HasHTMLTagName(u"hr") ||
                 element.HasHTMLTagName(u"span") ||
                 element.HasHTMLTagName(u"div")
             ? option_slot()
             : nullptr;
}

void ListBoxSelectType::DidSelectOption(
    HTMLOptionElement* element,
    HTMLSelectElement::SelectOptionFlags flags) {
  // We should update active selection after finishing OPTION state change
  // because SetActiveSelectionAnchor() stores OPTION's selection state.
  if (!element) {
    return;
  }
  const bool is_single = !select_->IsMultiple();
  const bool deselect_other_options =
      flags & HTMLSelectElement::kDeselectOtherOptionsFlag;
  // SetActiveSelectionAnchor is O(N).
  if (!active_selection_anchor_ || is_single || deselect_other_options) {
    SetActiveSelectionAnchor(element);
  }
  if (!active_selection_end_ || is_single || deselect_other_options) {
    SetActiveSelectionEnd(element);
  }
}

bool ListBoxSelectType::DefaultEventHandler(Event& event) {
  const KeyboardEvent* const keyboard_event = AsKeyboardEvent(event);
  if (!keyboard_event) {
    return false;
  }
  if (event.Type() == u"keydown") {
    return HandleKeydownEvent(*keyboard_event);
  }
  return event.Type() == u"keypress" &&
         HandleKeypressEvent(event, keyboard_event->KeyCode());
}

bool ListBoxSelectType::HandleKeydownEvent(const KeyboardEvent& event) {
  const std::u16string& key = event.Key();
  bool handled = false;
  HTMLOptionElement* end_option = nullptr;
  const PhysicalToLogical<std::u16string_view> key_mapper(
      select_->GetComputedStyle()->GetWritingDirection(), u"ArrowUp",
      u"ArrowRight", u"ArrowDown", u"ArrowLeft");
  const std::u16string_view key_next = key_mapper.BlockEnd();
  const std::u16string_view key_previous = key_mapper.BlockStart();
  if (!active_selection_end_) {
    // Initialize the end index
    if (key == key_next || key == u"PageDown") {
      HTMLOptionElement* const start_option = select_->LastSelectedOption();
      handled = true;
      end_option = key == key_next ? NextSelectableOption(start_option)
                                   : NextSelectableOptionPageAway(
                                         start_option, kSkipForwards);
    } else if (key == key_previous || key == u"PageUp") {
      HTMLOptionElement* const start_option = select_->SelectedOption();
      handled = true;
      end_option = key == key_previous ? PreviousSelectableOption(start_option)
                                       : NextSelectableOptionPageAway(
                                             start_option, kSkipBackwards);
    }
  } else {
    // Set the end index based on the current end index.
    if (key == key_next) {
      end_option = NextSelectableOption(active_selection_end_.Get());
      handled = true;
    } else if (key == key_previous) {
      end_option = PreviousSelectableOption(active_selection_end_.Get());
      handled = true;
    } else if (key == u"PageDown") {
      end_option = NextSelectableOptionPageAway(active_selection_end_.Get(),
                                                kSkipForwards);
      handled = true;
    } else if (key == u"PageUp") {
      end_option = NextSelectableOptionPageAway(active_selection_end_.Get(),
                                                kSkipBackwards);
      handled = true;
    }
  }
  if (key == u"Home") {
    end_option = FirstSelectableOption();
    handled = true;
  } else if (key == u"End") {
    end_option = LastSelectableOption();
    handled = true;
  }

  const bool is_control_key = event.CtrlKey();

  if (select_->IsMultiple() && event.KeyCode() == ' ' && is_control_key &&
      active_selection_end_) {
    // Use ctrl+space to toggle selection change.
    ToggleSelection(*active_selection_end_);
    return true;
  }

  if (!end_option || !handled) {
    return false;
  }

  // Save the selection so it can be compared to the new selection
  // when dispatching change events immediately after making the new
  // selection.
  SaveLastSelection();

  SetActiveSelectionEnd(end_option);

  is_in_non_contiguous_selection_ = select_->IsMultiple() && is_control_key;
  const bool select_new_item = !select_->IsMultiple() || event.ShiftKey() ||
                               !is_in_non_contiguous_selection_;
  if (select_new_item) {
    active_selection_state_ = true;
  }
  // If the anchor is uninitialized, or if we're going to deselect all
  // other options, then set the anchor index equal to the end index.
  const bool deselect_others =
      !select_->IsMultiple() || (!event.ShiftKey() && select_new_item);
  if (!active_selection_anchor_ || deselect_others) {
    if (deselect_others) {
      select_->DeselectItemsWithoutValidation();
    }
    SetActiveSelectionAnchor(active_selection_end_.Get());
  }

  if (select_new_item) {
    UpdateListBoxSelection(deselect_others);
    ListBoxOnChange();
  }
  UpdateMultiSelectFocus();
  return true;
}

bool ListBoxSelectType::HandleKeypressEvent(Event& event, int32_t key_code) {
  if (key_code == '\r') {
    if (HTMLFormElement* const form = select_->Form()) {
      form->SubmitImplicitly(event, false);
    }
    return true;
  }
  if (select_->IsMultiple() && key_code == ' ' &&
      is_in_non_contiguous_selection_) {
    HTMLOptionElement* option = active_selection_end_.Get();
    // If there's no active selection,
    // act as if "ArrowDown" had been pressed.
    if (!option) {
      option = NextSelectableOption(select_->LastSelectedOption());
    }
    if (option) {
      // Use space to toggle selection change.
      ToggleSelection(*option);
      return true;
    }
  }
  return false;
}

void ListBoxSelectType::OptionRemoved(HTMLOptionElement& option) {
  if (active_selection_anchor_ == &option) {
    active_selection_anchor_.Clear();
  }
  if (active_selection_end_ == &option) {
    active_selection_end_.Clear();
  }
}

void ListBoxSelectType::SaveLastSelection() {
  last_on_change_selection_.clear();
  const HeapVector<HTMLElement>& items = select_->GetListItems();
  for (size_t i = 0; i < items.size(); ++i) {
    const HTMLOptionElement* const option = AsOption(*items[i]);
    last_on_change_selection_.push_back(option && option->Selected());
  }
}

void ListBoxSelectType::UpdateMultiSelectFocus() {
  if (!select_->IsMultiple()) {
    return;
  }

  for (HTMLOptionElement& option : select_->GetOptionList()) {
    if (option.IsDisabledFormControl() || !option.GetLayoutObject()) {
      continue;
    }
    option.SetMultiSelectFocusedState(&option == active_selection_end_.Get() &&
                                      is_in_non_contiguous_selection_);
  }
}

// Returns the index of the next valid item one page away from `start_option`
// in direction `direction`.
HTMLOptionElement* ListBoxSelectType::NextSelectableOptionPageAway(
    HTMLOptionElement* start_option,
    SkipDirection direction) const {
  const auto item_count = static_cast<int32_t>(select_->GetListItems().size());
  // -1 so we still show context. A size that no int holds is more than any
  // list has.
  const int32_t page_size = static_cast<int32_t>(
      std::min<uint32_t>(select_->ListBoxSize() - 1, item_count));

  // One page away, but not outside valid bounds.
  // If there is a valid option item one page away, the index is chosen.
  // If there is no exact one page away valid option, returns start_index or
  // the most far index.
  const int32_t start_index = start_option ? start_option->ListIndex() : -1;
  const int32_t edge_index = direction == kSkipForwards ? 0 : item_count - 1;
  const int32_t skip_amount =
      page_size +
      (direction == kSkipForwards ? start_index : edge_index - start_index);
  return NextValidOption(edge_index, direction, skip_amount);
}

void ListBoxSelectType::ToggleSelection(HTMLOptionElement& option) {
  // UpdateSelectedState() with SelectionMode::kNotChangeOthers.
  // Save the selection so it can be compared to the new selection when
  // dispatching change events during mouseup, or after autoscroll finishes.
  SaveLastSelection();

  active_selection_state_ = true;
  // Keep track of whether an active selection (like during drag selection),
  // should select or deselect.
  if (option.Selected()) {
    active_selection_state_ = false;
    option.SetSelectedState(false);
    option.SetDirty(true);
  }
  // Set the selection state of the clicked OPTION.
  if (!option.IsDisabledFormControl()) {
    option.SetSelectedState(true);
    option.SetDirty(true);
  }
  SetListBoxActiveSelection(&option);
  UpdateListBoxSelection(/*deselect_other_options=*/false);

  ListBoxOnChange();
}

void ListBoxSelectType::UpdateListBoxSelection(bool deselect_other_options) {
  DCHECK(select_->GetLayoutObject());
  const HTMLOptionElement* const anchor_option = active_selection_anchor_.Get();
  const HTMLOptionElement* const end_option = active_selection_end_.Get();
  const int32_t anchor_index = anchor_option ? anchor_option->Index() : -1;
  const int32_t end_index = end_option ? end_option->Index() : -1;
  const int32_t start = std::min(anchor_index, end_index);
  const int32_t end = std::max(anchor_index, end_index);

  int32_t i = 0;
  for (HTMLOptionElement& option : select_->GetOptionList()) {
    if (option.IsDisabledFormControl() || !option.GetLayoutObject()) {
      ++i;
      continue;
    }
    if (i >= start && i <= end) {
      option.SetSelectedState(active_selection_state_);
      option.SetDirty(true);
    } else if (deselect_other_options ||
               i >= static_cast<int32_t>(
                        cached_state_for_active_selection_.size())) {
      option.SetSelectedState(false);
      option.SetDirty(true);
    } else {
      option.SetSelectedState(cached_state_for_active_selection_[i]);
    }
    ++i;
  }

  UpdateMultiSelectFocus();
}

void ListBoxSelectType::SelectAll() {
  if (!select_->GetLayoutObject() || !select_->IsMultiple()) {
    return;
  }

  // Save the selection so it can be compared to the new selectAll selection
  // when dispatching change events.
  SaveLastSelection();

  active_selection_state_ = true;
  SetActiveSelectionAnchor(NextSelectableOption(nullptr));
  SetActiveSelectionEnd(PreviousSelectableOption(nullptr));

  UpdateListBoxSelection(/*deselect_other_options=*/false);
  ListBoxOnChange();
}

void ListBoxSelectType::SaveListboxActiveSelection() {
  // Cache the selection state so we can restore the old selection as the new
  // selection pivots around this anchor index.
  // Example:
  // 1. Press the mouse button on the second OPTION
  //   active_selection_anchor_ points the second OPTION.
  // 2. Drag the mouse pointer onto the fifth OPTION
  //   active_selection_end_ points the fifth OPTION, OPTIONs at 1-4 indices
  //   are selected.
  // 3. Drag the mouse pointer onto the fourth OPTION
  //   active_selection_end_ points the fourth OPTION, OPTIONs at 1-3 indices
  //   are selected.
  //   UpdateListBoxSelection needs to clear selection of the fifth OPTION.
  cached_state_for_active_selection_.clear();
  for (const HTMLOptionElement& option : select_->GetOptionList()) {
    cached_state_for_active_selection_.push_back(option.Selected());
  }
}

void ListBoxSelectType::ListBoxOnChange() {
  const HeapVector<HTMLElement>& items = select_->GetListItems();
  const cppgc::Persistent<HTMLSelectElement> select(select_.Get());

  // If the cached selection list is empty, or the size has changed, then fire
  // 'change' event, and return early.
  // FIXME: Why? This looks unreasonable.
  if (last_on_change_selection_.empty() ||
      last_on_change_selection_.size() != items.size()) {
    select->DispatchChangeEvent();
    return;
  }

  // Update last_on_change_selection_ and fire a 'change' event.
  bool fire_on_change = false;
  for (size_t i = 0; i < items.size(); ++i) {
    const HTMLOptionElement* const option = AsOption(*items[i]);
    const bool selected = option && option->Selected();
    if (selected != last_on_change_selection_[i]) {
      fire_on_change = true;
    }
    last_on_change_selection_[i] = selected;
  }

  if (fire_on_change) {
    select->DispatchInputEvent();
    select->DispatchChangeEvent();
  }
}

// static
SelectType* SelectType::Create(HTMLSelectElement& select) {
  if (select.UsesMenuList()) {
    return bindings::MakeGarbageCollected<MenuListSelectType>(select);
  }
  return bindings::MakeGarbageCollected<ListBoxSelectType>(select);
}

SelectType::SelectType(HTMLSelectElement& select) : select_(&select) {}

SelectType::~SelectType() = default;

void SelectType::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(select_);
  visitor->Trace(option_slot_);
}

Element* SelectType::InnerElement() const {
  return nullptr;
}

Element* SelectType::PopoverPickerElement() const {
  return nullptr;
}

HTMLSlotElement& SelectType::CreateOptionSlot() {
  option_slot_ = HTMLSlotElement::Create(select_->GetDocument());
  option_slot_->SetAttributeWithoutValidation(u"id", kIdSelectOptions);
  return *option_slot_;
}

HTMLOptionElement* SelectType::NextValidOption(int32_t list_index,
                                               SkipDirection direction,
                                               int32_t skip) const {
  const HeapVector<HTMLElement>& list_items = select_->GetListItems();
  HTMLOptionElement* last_good_option = nullptr;
  const auto size = static_cast<int32_t>(list_items.size());
  for (list_index += direction; list_index >= 0 && list_index < size;
       list_index += direction) {
    --skip;
    HTMLOptionElement* const option = AsOption(*list_items[list_index]);
    if (!option) {
      continue;
    }
    if (option->IsDisplayNone()) {
      continue;
    }
    if (option->IsDisabledFormControl()) {
      continue;
    }
    if (!select_->UsesMenuList() && !option->GetLayoutObject()) {
      continue;
    }
    last_good_option = option;
    if (skip <= 0) {
      break;
    }
  }
  return last_good_option;
}

HTMLOptionElement* SelectType::NextSelectableOption(
    HTMLOptionElement* start_option) const {
  return NextValidOption(start_option ? start_option->ListIndex() : -1,
                         kSkipForwards, 1);
}

HTMLOptionElement* SelectType::PreviousSelectableOption(
    HTMLOptionElement* start_option) const {
  return NextValidOption(
      start_option ? start_option->ListIndex() : select_->OptionCount(),
      kSkipBackwards, 1);
}

HTMLOptionElement* SelectType::FirstSelectableOption() const {
  return NextValidOption(-1, kSkipForwards, 1);
}

HTMLOptionElement* SelectType::LastSelectableOption() const {
  return NextValidOption(select_->OptionCount(), kSkipBackwards, 1);
}

}  // namespace mitto
