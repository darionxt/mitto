// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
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
// The select element, as Blink's HTMLSelectElement: its option list, with
// the optgroups and hr elements that make its list items, the selectedness
// of its options, which its selection algorithm keeps as options come, go
// and change, and as its multiple and size attributes change, a menu list's
// or a list box's (select_type.h), and the members of the interface that
// read and change them: options, selectedOptions, selectedIndex, value,
// length, add(), remove() and the indexed setter, and what the keys do that a
// person presses (select_type.h). Its popup, its rendering and its form state
// are not a Page's.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_select_element.cc

#ifndef MITTO_DOM_HTML_SELECT_ELEMENT_H_
#define MITTO_DOM_HTML_SELECT_ELEMENT_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "base/functional/callback_forward.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/option_list.h"
#include "mitto/dom/type_ahead.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class FormData;

class Element;
class Event;
class HTMLCollection;
class HTMLHRElement;
class HTMLOptGroupElement;
class HTMLOptionElement;
class HTMLOptionsCollection;
class HTMLSelectedContentElement;
class HTMLSlotElement;
class InputDeviceCapabilities;
class KeyboardEvent;
class SelectType;

namespace bindings {
class ExceptionState;
}  // namespace bindings

class HTMLSelectElement final : public HTMLFormControlElement {
 public:
  enum SelectOptionFlag {
    kDeselectOtherOptionsFlag = 1 << 0,
    kDispatchInputAndChangeEventFlag = 1 << 1,
    kMakeOptionDirtyFlag = 1 << 2,
    // Leaves the select's selectedcontent elements as they are.
    kDontUpdateSelectedcontentFlag = 1 << 3,
  };
  using SelectOptionFlags = unsigned;

  // The select and optgroup that an option, optgroup or hr is related to,
  // as Blink's SelectOptgroupDatalist has them. Blink's also has the
  // datalist, which only the experimental CustomizableCombobox reads, and
  // the select's child that holds an input, which only the experimental
  // FilterableSelect reads.
  struct SelectOptgroupDatalist {
    CPPGC_STACK_ALLOCATED();

   public:
    HTMLSelectElement* select = nullptr;
    HTMLOptGroupElement* optgroup = nullptr;
  };

  static HTMLSelectElement* Create(Document& document);

  explicit HTMLSelectElement(Document& document);
  ~HTMLSelectElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  // Element: the focus, whatever its tabindex, and a click.
  void AccessKeyAction() override;
  void Trace(cppgc::Visitor* visitor) const override;
  int32_t DefaultTabIndex() const override;
  // Element: a select brings up a keyboard, though not one of base appearance.
  bool MayTriggerVirtualKeyboard() const override;
  bool IsLabelable() const override;
  bool IsInteractiveContent() const override;

  // The members of the interface beyond its reflected attributes.
  std::u16string IDLExposedAutofillValue() const;
  void SetIDLExposedAutofillValue(const std::u16string& value);
  std::u16string Type() const;
  // The same object on every read.
  HTMLOptionsCollection* Options();
  HTMLCollection* SelectedOptions();
  uint32_t Length();
  void SetLength(uint32_t new_len, bindings::ExceptionState& exception_state);
  Element* Item(uint32_t index);
  HTMLOptionElement* NamedItem(const std::u16string& name);
  void Add(const bindings::HTMLOptionElementOrHTMLOptGroupElement& element,
           const std::optional<bindings::HTMLElementOrLong>& before,
           bindings::ExceptionState& exception_state);
  using Node::Remove;
  void Remove(int32_t option_index);
  void AnonymousIndexedSetter(uint32_t index,
                              HTMLOptionElement* value,
                              bindings::ExceptionState& exception_state);
  int32_t SelectedIndex() const;
  void SetSelectedIndex(int32_t index);
  std::u16string ValueForBinding() const { return Value(); }
  void SetValueForBinding(const std::u16string& value);

  std::u16string Value() const;
  uint32_t size() const { return size_; }
  bool IsMultiple() const { return is_multiple_; }
  bool UsesMenuList() const { return uses_menu_list_; }
  OptionList GetOptionList() const { return OptionList(*this); }
  // Its options, optgroups and hr elements, as Blink's GetListItems().
  const HeapVector<HTMLElement>& GetListItems() const;
  int32_t ListIndexForOption(const HTMLOptionElement& option) const;
  HTMLOptionElement* SelectedOption() const;
  HTMLOptionElement* LastSelectedOption() const;
  // How many rows a list box shows.
  uint32_t ListBoxSize() const;
  // What a menu list of several options shows unless it is one that is
  // selected.
  std::u16string MultipleOptionsSelectedText(uint32_t selected_count) const;

  // Element::SupportsBaseAppearance(): whether the look that only CSS gives a
  // control is this one's for `appearance`. Not for a menu list that takes
  // several options.
  bool SupportsBaseAppearance(AppearanceValue appearance) const;
  // Whether it has that look, by the style that it has.
  bool IsAppearanceBase() const;
  // Whether the first element child of a menu list is a button, which a menu
  // list of that look shows.
  bool HasSlottedButton() const;
  // Whether :-internal-select-has-slotted-button matches it. Blink matches that
  // anew when a button comes or goes, but not when another element takes the
  // place of the first or gives it back: then the select shows neither the
  // button nor the option.
  bool MatchesHasSlottedButton() const;
  // The part of a menu list that shows the label of its option, and the
  // popover that its options are in. Null for a list box, and until the shadow
  // tree is there.
  Element* InnerElement() const;
  Element* PopoverPickerElement() const;
  // Whether `element` is such a popover.
  static bool IsPopoverPickerElement(const Element& element);
  // What `option` shows is another one.
  void OptionElementChildrenChanged(const HTMLOptionElement& option);

  // Node: its shadow tree comes with the document's next boxes.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;
  // Element.
  HTMLSlotElement* UserAgentSlotFor(const Node& child) const override;
  void UpdateUserAgentShadowTree() override;
  void DidRecalcStyle(const ComputedStyle& style) override;
  // Its list items as what the user types is looked for in them: the place of
  // the first that is selected, or -1, how many there are, and what the one at
  // `index` shows, which is nothing for one that can't be selected.
  int32_t IndexOfSelectedOption() const;
  int32_t OptionCount() const;
  std::u16string OptionAtIndex(int32_t index) const;
  // ListedElement: whether it is required and nothing but a placeholder
  // label option is selected, as Blink's ValueMissing() says, and the
  // message of that.
  bool ValueMissing() const override;
  std::u16string ValidationMessage() const override;
  // Its name with the value of each selected option that is not disabled,
  // as Blink's AppendToFormData() gives them.
  void AppendToFormData(FormData& form_data) override;
  // The selected index setter's work for the options collection's indexed
  // setter too, as Blink's SetOption().
  void SetOption(uint32_t index,
                 HTMLOptionElement* option,
                 bindings::ExceptionState& exception_state);

  // An option's access key: it gives the select the focus and selects
  // `option`, or deselects it if it is selected.
  void SelectOptionByAccessKey(HTMLOptionElement* option);
  // The user selects every option of a list box.
  bool CanSelectAll() const { return !UsesMenuList(); }
  void SelectAll();

  // What its options, optgroups and hr elements tell it.
  void OptionSelectionStateChanged(HTMLOptionElement* option,
                                   bool option_is_selected);
  void OptionInserted(HTMLOptionElement& option, bool option_is_selected);
  void OptionRemoved(HTMLOptionElement& option);
  void OptGroupInsertedOrRemoved(HTMLOptGroupElement& optgroup);
  void HrInsertedOrRemoved(HTMLHRElement& hr);
  // Its selectedOptions collection finds them again.
  void InvalidateSelectedItems();

  // The selectedcontent elements within it, in tree order, as they come and
  // go, which copy its selected option.
  void SelectedContentElementInserted(
      HTMLSelectedContentElement* inserted_selectedcontent);
  void SelectedContentElementRemoved(
      HTMLSelectedContentElement* removed_selectedcontent);
  bool HasDescendantSelectedcontentElements() const;
  // UpdateAllSelectedcontentsSingle and UpdateAllSelectedcontentsMultiple
  // clone the selected option(s) into all descendant selectedcontent
  // elements. UpdateAllSelectedcontents calls either
  // UpdateAllSelectedcontentsMultiple or UpdateAllSelectedcontentsSingle
  // based on whether this select is multiple or not. Using the other two
  // UpdateAllSelectedcontents methods is preferred when possible. A multiple
  // select updates none, as Chrome 157 does without its experimental
  // SelectedcontentMultiple.
  void UpdateAllSelectedcontentsSingle(HTMLOptionElement* selected_option);
  void UpdateAllSelectedcontentsMultiple();
  void UpdateAllSelectedcontents();
  // UpdateSelectedcontent clones the contents of the selected option
  // elements into the provided selectedcontent element.
  void UpdateIndividualSelectedcontent(
      HTMLSelectedContentElement& selectedcontent);
  // The agent's microtask queue that Blink's selectedcontent updates go to,
  // as GetDocument().GetAgent().event_loop()->EnqueueMicrotask(): in the
  // context of the document's window, or the current one for a document of
  // none.
  static void EnqueueAgentMicrotask(Document& document, base::OnceClosure task);

  // showPicker(): Blink's checks, and the user activation that it consumes,
  // but no picker, which a Page has none of.
  void ShowPicker(bindings::ExceptionState& exception_state);

  // The select that `element` belongs to, and the optgroup, as Blink's
  // WalkAncestorsForRelatedParts() finds them.
  static SelectOptgroupDatalist WalkAncestorsForRelatedParts(
      const Element& element);
  // Whether its option list skips the descendants of `element`.
  bool ShouldIgnoreDescendantsForElementTraversals(
      const Element& element) const;

  // Node: an option child that leaves tells it, as Blink has it, once all
  // of them have left when RemoveChildren() takes them out.
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;
  // Element: its size and multiple attributes, a copy's too.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  void DidCloneAttributes() override;
  void DispatchFocusEvent(
      Element* old_focused_element,
      FocusType type,
      InputDeviceCapabilities* source_capabilities) override;
  void DispatchBlurEvent(Element* new_focused_element,
                         FocusType type,
                         InputDeviceCapabilities* source_capabilities) override;
  // Node: the keys that select an option, by its place or by its text.
  void DefaultEventHandler(Event& event) override;
  // HTMLFormControlElement: each option's selected attribute as its
  // selectedness, none dirty, then the select's reset of its selection, as
  // Blink's ResetImpl().
  void ResetImpl() override;

 private:
  friend class ListBoxSelectType;
  friend class MenuListSelectType;

  enum ResetReason {
    kResetReasonSelectedOptionRemoved,
    kResetReasonOptionInsertedOrRemoved,
    kResetReasonOthers
  };

  // ParseAttribute() of its size and multiple attributes.
  void ParseAttribute(const QualifiedName& name,
                      const std::u16string* new_value);
  // "Ask for a reset".
  void ResetToDefaultSelection(ResetReason reason = kResetReasonOthers);
  void SelectOption(HTMLOptionElement* element, SelectOptionFlags flags);
  // Whether any option's selectedness changed.
  bool DeselectItemsWithoutValidation(
      HTMLOptionElement* exclude_element = nullptr);
  void TypeAheadFind(const KeyboardEvent& event);
  void ParseMultipleAttribute(const std::u16string* value);
  void UpdateUsesMenuList();
  void ChangeRendering();
  // The shadow tree, or the label that it shows, is out of date.
  void ScheduleShadowTreeUpdate();
  // A menu list shows its label anew.
  void DidChangeLabel();
  void SetRecalcListItems();
  void RecalcListItems() const;
  HTMLOptionElement* OptionAtListIndex(int32_t list_index) const;

  mutable HeapVector<HTMLElement> list_items_;
  // Blink's TreeOrderedList of its selectedcontent elements.
  HeapVector<HTMLSelectedContentElement> descendant_selectedcontents_;
  // The option children that RemoveChildren() took out so far, which it
  // tells of once the last child has gone.
  HeapVector<HTMLOptionElement> options_removed_with_all_children_;
  // The option of a menu list's last change, as MenuListSelectType sets it.
  cppgc::Member<HTMLOptionElement> last_on_change_option_;
  cppgc::Member<SelectType> select_type_;
  TypeAhead type_ahead_;
  cppgc::Member<HTMLOptionsCollection> options_;
  cppgc::Member<HTMLCollection> selected_options_;
  uint32_t size_ = 0;
  bool is_multiple_ = false;
  bool uses_menu_list_ = true;
  mutable bool should_recalc_list_items_ = false;
  bool is_shadow_tree_update_scheduled_ = false;
  // See MatchesHasSlottedButton().
  mutable bool had_slotted_button_ = false;
  // The look of the options that UpdateMutationObserver() last went by, or null
  // before the first style.
  std::optional<bool> was_appearance_base_;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_SELECT_ELEMENT_H_
