// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2010, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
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
// The option element, as Blink's HTMLOptionElement: its selectedness and
// dirtiness, which the selected attribute sets while it is clean, its text,
// label, value and index, and the select and optgroup that it belongs to,
// which it finds again as it is inserted and removed and tells of its
// coming and going. Its selectedness is a select's to keep in line with the
// select's selection algorithm (html_select_element.h).
//
// Upstream: third_party/blink/renderer/core/html/forms/html_option_element.cc

#ifndef MITTO_DOM_HTML_OPTION_ELEMENT_H_
#define MITTO_DOM_HTML_OPTION_ELEMENT_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/dom/html_element.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ComputedStyle;
class HTMLDataListElement;
class HTMLOptGroupElement;
class HTMLSelectElement;
class HTMLSlotElement;
class HTMLSpanElement;
class OptionTextObserver;

class HTMLOptionElement final : public HTMLElement {
 public:
  static HTMLOptionElement* Create(Document& document);

  // new Option(data, value, defaultSelected, selected), in the current
  // window's document: a text child of the data, the value and selected
  // attributes, and its selectedness, as Blink's CreateForJSConstructor()
  // makes it.
  static HTMLOptionElement* CreateForJSConstructor(
      const std::u16string& data,
      const std::optional<std::u16string>& value,
      bool default_selected,
      bool selected);

  explicit HTMLOptionElement(Document& document);
  ~HTMLOptionElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface beyond its reflected attributes: label and
  // value are their content attributes, or the option's text while those
  // are missing.
  std::u16string Label() const;
  // What it shows, which what the user types is looked for in: its label
  // attribute unless it is empty, else its text.
  std::u16string DisplayLabel() const;
  // That with four spaces before it if the option is in an optgroup.
  std::u16string TextIndentedToRespectGroupLabel() const;
  void SetLabel(const std::u16string& label);
  std::u16string Value() const;
  void SetValue(const std::u16string& value);
  std::u16string Text() const;
  // Replaces its children with a text of `text`, and keeps a menu list's
  // selected index.
  void SetText(const std::u16string& text);
  // Its place in its select's options, or 0 without a select.
  int32_t Index() const;
  bool SelectedForBinding() const { return Selected(); }
  // selected's setter, which makes the option dirty unless it is a select's
  // and its selectedness stays.
  void SetSelectedForBinding(bool selected);
  // Its select's form, as Blink's formForBinding() gives it.
  HTMLElement* FormForBinding() const;

  bool Selected() const { return is_selected_; }
  // Its selectedness, and the select's selection algorithm after it.
  void SetSelected(bool selected);
  // Its selectedness alone, as its select sets it, and the option's own
  // mutation observer after it unless `skip_mutation_observer_update`.
  void SetSelectedState(bool selected,
                        bool skip_mutation_observer_update = false);
  void SetDirty(bool value) { is_dirty_ = value; }
  // Whether the keys are at it without selecting it, as Ctrl with an arrow
  // moves in a list box that takes several: what
  // :-internal-multi-select-focus matches.
  bool IsMultiSelectFocused() const { return is_multi_select_focused_; }
  void SetMultiSelectFocusedState(bool focused);

  // The select that it belongs to, which WalkAncestorsForRelatedParts()
  // finds (html_select_element.h), kept as it is inserted and removed.
  HTMLSelectElement* OwnerSelectElement() const {
    return nearest_ancestor_select_.Get();
  }
  // Its place in its select's list items, or -1.
  int32_t ListIndex() const;
  // Whether `display: none`, of its own or of what is around it in its
  // select, hides it. The styles of the select's list are up to date after.
  bool IsDisplayNone();

  // Element: it is selected in its select, or no longer.
  void AccessKeyAction() override;

  // Element: it needs its shadow tree once it has a box, which one of a
  // drop-down has if the page's rules show the picker.
  void DidRecalcStyle(const ComputedStyle& style) override;

  // Its own disabled attribute.
  bool OwnElementDisabled() const;
  // Node: its own disabled attribute or its optgroup's.
  bool IsDisabledFormControl() const override;
  // Element: an option of a drop-down select can't have the focus; another
  // can as an HTML element can, by a tabindex. A select of `appearance:
  // base-select`, whose options can, is a Known Gap.
  FocusableState SupportsFocus() const override;

  // :default, :enabled and :disabled, which a disabled select disables too.
  bool MatchesDefaultPseudoClass() const;
  bool MatchesEnabledPseudoClass() const;
  bool MatchesDisabledPseudoClass() const;

  // Node: it finds its select and optgroup again, and tells its select. A
  // selected one that comes into a select updates the select's
  // selectedcontent elements once its subtree is in, or in a microtask if
  // it moved there.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void DidNotifySubtreeInsertionsToDocument() override;
  void RemovedFrom(Node& insertion_point) override;

  // FinishParsingChildren(): the parser has put in all of its children, so
  // a selected one updates its select's selectedcontent elements.
  void FinishParsingChildren();

  // Node: its text may have changed, and from its first element child on, its
  // own mutation observer may watch its descendants.
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;
  // Blink's UpdateMutationObserver(): the option gets its own mutation
  // observer of its descendants' text while it needs one, and loses it after.
  // One that comes with new styles reads the text it missed in a later task.
  void UpdateMutationObserver(bool in_style_recalc);
  // What its text's change tells, as Blink's DidChangeTextContent() does: the
  // <datalist> that it is in, what a select shows and the option's label in its
  // shadow tree. A Page finds a select's validity again each time
  // (listed_element.h).
  void DidChangeTextContent();

  // Its shadow tree of the user agent's, which comes or is brought up to date
  // with the document's next boxes: its label, and a slot for its children in
  // case that is hidden. An option of a menu list has one only if elements have
  // come into it, as no picker opens in a Page and nothing else shows it.
  void ScheduleShadowTreeUpdate();
  // Element.
  HTMLSlotElement* UserAgentSlotFor(const Node& child) const override;
  void UpdateUserAgentShadowTree() override;
  // Node.
  void DidMoveToNewDocument(Document& old_document) override;
  // The closest <datalist> that it is in, or null.
  HTMLDataListElement* OwnerDataListElement() const;

  // Element: the selected attribute sets a clean option's selectedness, a
  // copy's too, and its <datalist> hears of another value.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  void DidCloneAttributes() override;

 private:
  // The text of its descendants but those of a script, HTML's or SVG's.
  std::u16string CollectOptionInnerText() const;
  // CollectOptionInnerText() with its HTML spaces stripped and collapsed.
  std::u16string CollapsedText() const;
  void WalkAncestorsAndUpdate();
  // Blink's NeedsMutationObserver(): an option with an element child that a
  // menu list renders, its selected one. A list box's options need one once
  // the select has a style.
  bool NeedsMutationObserver() const;
  // Whether it is in the picker of a drop-down that does not show. As its own
  // style is made, that of the picker is up to date.
  bool IsInClosedPicker() const;
  void PostLabelUpdate();
  // Its label shows what it knows of its text and its label attribute now.
  void UpdateLabel();

  cppgc::Member<HTMLSelectElement> nearest_ancestor_select_;
  cppgc::Member<HTMLOptGroupElement> nearest_ancestor_optgroup_;
  // Its own observer of its descendants' text, as Blink's text_observer_.
  cppgc::Member<OptionTextObserver> text_observer_;
  cppgc::Member<HTMLSpanElement> label_container_;
  cppgc::Member<HTMLSlotElement> slot_;
  bool is_selected_ = false;
  bool is_dirty_ = false;
  bool is_multi_select_focused_ = false;
  // Whether an element child has come, as Blink's was_element_inserted_:
  // until then, its children's changes tell it of each change of its text.
  bool was_element_inserted_ = false;
  // From then on, its text as it last heard of it, which its label shows.
  std::u16string label_text_;
  // The version of the document's tree that this text is of.
  std::optional<uint64_t> label_text_version_;
  bool is_label_update_posted_ = false;
  bool is_shadow_tree_update_scheduled_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_OPTION_ELEMENT_H_
