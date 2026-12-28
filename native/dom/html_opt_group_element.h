// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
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
// The optgroup element, as Blink's HTMLOptGroupElement: its disabled
// attribute disables its options, and it tells the select that it belongs
// to when it comes and goes, so that the select counts its list items again.
// Its label and the rendering of its legend are the select's rendering,
// which a Page does not have.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_opt_group_element.cc

#ifndef MITTO_DOM_HTML_OPT_GROUP_ELEMENT_H_
#define MITTO_DOM_HTML_OPT_GROUP_ELEMENT_H_

#include "mitto/dom/html_element.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class HTMLDivElement;
class HTMLSelectElement;
class HTMLSlotElement;

class HTMLOptGroupElement final : public HTMLElement {
 public:
  static HTMLOptGroupElement* Create(Document& document);

  explicit HTMLOptGroupElement(Document& document);
  ~HTMLOptGroupElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  // Element: that of its select, unless that has the focus.
  void AccessKeyAction() override;
  void Trace(cppgc::Visitor* visitor) const override;

  // Node: its disabled attribute.
  bool IsDisabledFormControl() const override;
  // Element: an optgroup of a drop-down select can't have the focus; another
  // can as an HTML element can, by a tabindex.
  FocusableState SupportsFocus() const override;

  // :enabled and :disabled, which a disabled select disables too.
  bool MatchesEnabledPseudoClass() const;
  bool MatchesDisabledPseudoClass() const;

  // The select that it belongs to, kept as it is inserted and removed.
  HTMLSelectElement* OwnerSelectElement() const { return owner_select_.Get(); }

  // OptGroupLabelElement(): what shows its label in its shadow tree of the user
  // agent's, which comes or is brought up to date with the document's next
  // boxes. Null before that.
  HTMLDivElement* LabelElement() const { return label_.Get(); }

  // Node: it finds its select again, and tells it.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;
  // Node: a <legend> child is shown in place of the label.
  void ChildrenChanged(ChildrenChangeType type,
                       Node& child,
                       bool by_parser) override;
  // Element.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;
  HTMLSlotElement* UserAgentSlotFor(const Node& child) const override;
  void UpdateUserAgentShadowTree() override;

 private:
  void ScheduleShadowTreeUpdate();

  cppgc::Member<HTMLSelectElement> owner_select_;
  cppgc::Member<HTMLDivElement> label_;
  cppgc::Member<HTMLSlotElement> slot_;
  bool is_shadow_tree_update_scheduled_ = false;
  // Whether a <legend> takes the place of its label.
  bool is_label_hidden_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_OPT_GROUP_ELEMENT_H_
