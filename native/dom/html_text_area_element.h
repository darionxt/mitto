// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2010 Apple Inc. All rights
// reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
// Copyright (C) 2007 Samuel Weinig (sam@webkit.org)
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
// The textarea element, as Blink's HTMLTextAreaElement: its value, which
// follows the text of its children, its default value, until a script sets
// it, with its line endings as line feeds, and the copy of it that a clone
// keeps. What a user types, its rendering and the hard wrapping of its value
// come later (roadmap, M9).
//
// Upstream: third_party/blink/renderer/core/html/forms/html_text_area_element.h
// Upstream: third_party/blink/renderer/core/html/forms/html_text_area_element.cc

#ifndef MITTO_DOM_HTML_TEXT_AREA_ELEMENT_H_
#define MITTO_DOM_HTML_TEXT_AREA_ELEMENT_H_

#include <stdint.h>

#include <string>

#include "mitto/dom/text_control_element.h"

namespace mitto {

class FormData;

class HTMLTextAreaElement final : public TextControlElement {
 public:
  static HTMLTextAreaElement* Create(Document& document);

  explicit HTMLTextAreaElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  // Element: the focus alone.
  void AccessKeyAction() override;

  // The members of the interface beyond its reflected attributes: cols and
  // rows are the content attribute's positive integer, else 20 and 2, which
  // setting 0 writes.
  uint32_t Cols() const;
  void SetCols(uint32_t cols);
  uint32_t Rows() const;
  void SetRows(uint32_t rows);
  std::u16string IDLExposedAutofillValue() const;
  void SetIDLExposedAutofillValue(const std::u16string& value);
  std::u16string Type() const { return u"textarea"; }
  // The text of its Text children; setting it sets its text content.
  std::u16string DefaultValue() const;
  void SetDefaultValue(const std::u16string& default_value);
  std::u16string ValueForBinding() const { return Value(); }
  void SetValueForBinding(const std::u16string& value);
  // The length of its value, a CR LF counting as one.
  uint32_t TextLength() const;

  // TextControlElement:
  bool IsTextControl() const override;
  std::u16string Value() const override;
  void SetValue(const std::u16string& value,
                TextControlSetValueSelection selection) override;
  bool SupportsPlaceholder() const override;

  // What of `text` the maxlength attribute leaves room for, whose line breaks
  // count as one.
  std::u16string FilterBeforeTextInserted(const std::u16string& text) override;
  void SetFocused(bool now_focused, FocusType focus_type) override;
  // Element: `rows`, `cols` and `wrap` lay it out again.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  // Node:
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;
  // Element: a textarea brings up a keyboard, and puts back its selection
  // once it has the focus.
  int32_t DefaultTabIndex() const override;
  bool MayTriggerVirtualKeyboard() const override;
  void UpdateSelectionOnFocus(SelectionBehaviorOnFocus behavior,
                              const bindings::FocusOptions& options) override;
  // HTMLElement:
  bool IsLabelable() const override;
  bool IsInteractiveContent() const override;
  // ListedElement: required, mutable and empty; longer or shorter than the
  // maxlength and minlength attributes let a value be that the user has edited
  // last, as for an input; and the message of the first of them.
  bool ValueMissing() const override;
  bool TooLong() const override;
  bool TooShort() const override;
  std::u16string ValidationMessage() const override;
  // Its name and its value, with the line breaks of its layout for wrap=hard,
  // and the dirname attribute's entry.
  void AppendToFormData(FormData& form_data) override;

 protected:
  // TextControlElement: it has its shadow tree from the start.
  void CreateInnerEditorElementIfNecessary() override;
  bool IsInnerEditorValueEmpty() const override;
  Element* UpdatePlaceholderText() override;
  void SubtreeHasChanged() override;
  // Node: a copy keeps the value, which puts its selection at its start, and
  // whether it is dirty, as Blink's CloneNonAttributePropertiesFrom() has it.
  Node* CloneWithoutChildren(Document& document) const override;
  // HTMLFormControlElement: its default value, not dirty, as Blink's
  // ResetImpl() sets it.
  void ResetImpl() override;

 private:
  void SetNonDirtyValue(const std::u16string& value,
                        TextControlSetValueSelection selection);
  void SetValueCommon(const std::u16string& new_value,
                      TextControlSetValueSelection selection);

  std::u16string value_;
  bool is_dirty_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_TEXT_AREA_ELEMENT_H_
