// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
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
// The label element, as Blink's HTMLLabelElement: its labeled control is the
// labelable element that its for attribute names by ID in its tree, or
// without one its first labelable descendant, which the control attribute
// gives as it is; what it labels is that, or the element that the control's
// shadow root's reference target names, whose form owner its form attribute
// gives. A click on it, but on that element or on interactive content inside
// it, clicks that element, as Blink's DefaultEventHandler() does.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_label_element.cc

#ifndef MITTO_DOM_HTML_LABEL_ELEMENT_H_
#define MITTO_DOM_HTML_LABEL_ELEMENT_H_

#include "mitto/dom/html_element.h"

namespace mitto {

class HTMLLabelElement final : public HTMLElement {
 public:
  static HTMLLabelElement* Create(Document& document);

  explicit HTMLLabelElement(Document& document);

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  // Element: that of its control, or a click where it has none.
  void AccessKeyAction() override;

  // The members of the interface beyond its reflected attributes.
  HTMLElement* ControlForBinding() const;
  HTMLElement* FormForBinding() const;

  // The element it labels, the control's reference target for one whose
  // shadow root has one, as Blink's Control() gives it.
  HTMLElement* Control() const;

  // HTMLElement's: a label is interactive content.
  bool IsInteractiveContent() const override;

  // Element's: a label that can't have the focus gives it to its control,
  // whose selection comes back, except for an access key.
  using HTMLElement::Focus;
  void Focus(const FocusParams& params) override;

  // Element's: the element it labels follows it.
  void SetActive(bool active) override;
  void SetHovered(bool hovered) override;

  // Node's: Blink's activation behaviour, which a label has while it labels
  // an element with CleanUpActivationBehavior, and always without it, and
  // which does nothing itself: its default handler of a click does it.
  bool HasActivationBehavior() const override;
  // Blink's DefaultEventHandler(): a click that its listeners left alone,
  // unless it was on the element it labels or on interactive content inside
  // the label, fires the user agent's click at that element, for the click
  // (event_dispatcher.h), and is handled. Blink focuses the element first
  // for a click of the mouse, and leaves the click alone where a person
  // dragged across the label's text, which both come with the mouse (roadmap,
  // M9).
  void DefaultEventHandler(Event& event) override;

 private:
  // Blink's IsInInteractiveContent(): with
  // LabelInteractiveContentCheckBeforeHandler, on as in Chrome 157, whether
  // interactive content comes before the label on the click's path; without
  // it, whether `node` is in interactive content inside the label now.
  bool IsInInteractiveContent(const Event& event) const;
  bool IsInInteractiveContent(const Node* node) const;
  void DefaultEventHandlerInternal(Event& event);

  // Whether its click at the element it labels is being dispatched, which
  // that click does not repeat.
  bool processing_click_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_LABEL_ELEMENT_H_
