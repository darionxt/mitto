// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004-2007, 2009, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2004-2008, 2013, 2014 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
// Copyright (C) 2011 Nokia Corporation and/or its subsidiary(-ies)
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
// The DOM's HTMLElement: an element of the HTML namespace, and the class of
// those whose name has no interface of its own, such as section or b.
//
// Upstream: third_party/blink/renderer/core/html/html_element.h
// Upstream: third_party/blink/renderer/core/html/html_element.cc
// Upstream: third_party/blink/renderer/core/html/html_summary_element.cc

#ifndef MITTO_DOM_HTML_ELEMENT_H_
#define MITTO_DOM_HTML_ELEMENT_H_

#include <optional>
#include <string>
#include <string_view>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/trusted_string.h"
#include "mitto/dom/element.h"
#include "mitto/dom/popover_data.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-value.h"

namespace mitto {

class ElementInternals;
class HTMLFormElement;
class ListedElement;
class NodeList;

// The command that a command attribute names, as Blink's CommandEventType, of
// those that Chrome 157 enables (HTMLElement::GetCommandEventType()).
enum class CommandEventType {
  kNone,
  kCustom,
  kTogglePopover,
  kShowPopover,
  kHidePopover,
  kClose,
  kShowModal,
  kRequestClose,
};

class HTMLElement : public Element {
 public:
  static HTMLElement* Create(Document& document,
                             const std::u16string& local_name);

  HTMLElement(Document& document, const std::u16string& local_name);
  ~HTMLElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface beyond its reflected attributes.
  virtual std::u16string Autocapitalize() const;
  void SetAutocapitalize(const std::u16string& value);
  // The hidden attribute: false for none, "until-found" for that keyword in
  // any case, and true for any other value, as Blink's hidden() gives it.
  v8::Local<v8::Value> Hidden() const;
  // Null, false, "", 0 and NaN remove the attribute, "until-found" in any case
  // sets that, and any other value sets it empty, as Blink's setHidden() does.
  void SetHidden(
      const std::optional<bindings::BooleanOrUnrestrictedDoubleOrDOMString>&
          value);
  // The dir attribute limited to "ltr", "rtl" and "auto", as Blink's
  // ToValidDirValue() limits it.
  std::u16string Dir() const;
  void SetDir(const std::u16string& value);
  // The translate attribute of this element or the nearest HTML ancestor
  // that says "yes", "" or "no", and true for none.
  bool Translate() const;
  void SetTranslate(bool value);
  // "true", in any case, and a link with href and an image by default.
  virtual bool Draggable() const;
  // The alternative text of an image or an image button, null for none.
  virtual std::optional<std::u16string> AltText() const;
  void SetDraggable(bool value);
  // The spellcheck attribute of this element or the nearest ancestor that
  // says "true", "" or "false", and true for none, as Chrome's default is.
  bool Spellcheck() const;
  void SetSpellcheck(bool value);
  // The writingsuggestions attribute of this element or the nearest ancestor
  // that has one: "false" for that keyword in any case, else "true", as
  // Blink's writingSuggestions() reads it.
  std::u16string WritingSuggestions() const;
  void SetWritingSuggestions(const std::u16string& value);
  std::u16string ContentEditable() const;
  void SetContentEditable(const std::u16string& value,
                          bindings::ExceptionState& exception_state);
  // Whether the element is editable: its own or the nearest HTML ancestor's
  // contenteditable makes it so, or the designMode of the document it is
  // connected to does.
  bool IsContentEditableForBinding() const;
  // The text as it is rendered, and a Text node and <br>s in place of the
  // children, or of the element itself (element_inner_text.h).
  std::u16string InnerTextForBinding();
  void SetInnerTextForBinding(const bindings::TrustedString& value,
                              bindings::ExceptionState& exception_state);
  std::u16string OuterText() { return InnerTextForBinding(); }
  void SetOuterText(const std::u16string& text,
                    bindings::ExceptionState& exception_state);
  // Fires a click at the element, which runs its activation behaviour, as
  // Blink's HTMLElement::click() does for a script.
  void Click() { DispatchSimulatedClick(); }
  // Element: a click.
  void AccessKeyAction() override;

  // CSSOM View's offsets, which element_geometry.cc defines, as Blink's
  // unclosedOffsetParent() and offset*ForBinding() give them: offsetParent
  // retargeted out of the shadow trees that the element cannot see, and the
  // offsets added up through them to it.
  Element* UnclosedOffsetParent();
  int32_t OffsetTopForBinding();
  int32_t OffsetLeftForBinding();
  int32_t OffsetWidthForBinding();
  int32_t OffsetHeightForBinding();

  // The Popover API, as Blink's togglePopover(), showPopover() and
  // hidePopover() run it: the beforetoggle event, the popover stacks, which
  // showing an auto or hint popover closes down to its nearest open popover
  // ancestor, and the toggle event that a task fires, which a later change
  // folds into itself, and the focus, which a popover's autofocus delegate
  // gets as it shows, and the element that had it gets back as it hides. A
  // Page has no close watcher or light dismiss for a popover yet.
  bool TogglePopover(
      const std::optional<bindings::TogglePopoverOptionsOrBoolean>& options,
      bindings::ExceptionState& exception_state);
  void ShowPopover(const std::optional<bindings::ShowPopoverOptions>& options,
                   bindings::ExceptionState& exception_state);
  void HidePopover(bindings::ExceptionState& exception_state);

  // Whether its popover attribute makes it a popover, of which type.
  bool IsPopover() const { return popover_data_; }
  PopoverValueType PopoverType() const;
  // Whether it shows as a popover, which :popover-open matches, as Blink's
  // popoverOpen() says.
  bool PopoverOpen() const;
  PopoverData* GetPopoverData() const { return popover_data_.Get(); }
  // Blink's SetPopoverInvoker(): the popover's invoker, which knows of it as
  // the popover it invoked while the popover is open with it.
  void SetPopoverInvoker(Element* invoker);

  // Whether a popover that hides gives the focus back to the element that
  // had it before it showed, if the focus is in it.
  enum class HidePopoverFocusBehavior {
    kNone,
    kFocusPreviousElement,
  };
  enum class HidePopoverTransitionBehavior {
    kFireEventsAndWaitForTransitions,
    kNoEventsNoWaiting,
  };
  void ShowPopoverInternal(Element* invoker,
                           bindings::ExceptionState* exception_state);
  void HidePopoverInternal(Element* invoker,
                           HidePopoverFocusBehavior focus_behavior,
                           HidePopoverTransitionBehavior transition_behavior,
                           bindings::ExceptionState* exception_state);
  // Hides every open popover above `endpoint` in its stack, or every one for
  // null, as Blink's HideAllPopoversUntil() does.
  static void HideAllPopoversUntil(
      const HTMLElement* endpoint,
      Document& document,
      HidePopoverFocusBehavior focus_behavior,
      HidePopoverTransitionBehavior transition_behavior);
  // Blink's HandlePopoverLightDismissForClick(): the mouse was clicked, going
  // down at the one node and up at the other, which hides the popovers above
  // the one that both are in or invoke, or all if they are in none.
  static void HandlePopoverLightDismissForClick(const Node& pointer_down_target,
                                                const Node& pointer_up_target);
  // The open popover that an element entering the top layer, such as a
  // dialog that shows, is nested in, whose stack keeps its popovers open.
  static const HTMLElement* TopLayerElementPopoverAncestor(
      Element& top_layer_element);
  // Blink's InvokePopover(): shows the popover for `invoker`, or makes
  // `invoker` the element that showed it if it shows already. A Page has no
  // interest invokers, which need hover (roadmap, M9), so a command's invoker
  // always takes over, as it does in Blink.
  void InvokePopover(Element& invoker);

  // Commands, as Blink's HTMLElement has them.
  //
  // Blink's GetCommandEventType(): what a command attribute's value names, in
  // any case: a popover or dialog command, or a custom command, which starts
  // with "--". Chrome 157 enables no other: the commands of details, select,
  // input, media and fullscreen are behind HTMLCommandActionsV2, a test
  // feature, and the scroll and overscroll commands behind experimental
  // features, so their keywords name nothing.
  static CommandEventType GetCommandEventType(const std::u16string& action);
  // Whether it can invoke commands, as Blink's CanBeCommandInvoker() says:
  // none but a button, of the elements that Chrome 157 enables.
  virtual bool CanBeCommandInvoker() const;
  // CommandInvokerElement's command, as Blink's command(): the command
  // attribute's keyword in lower case, or its value if it is custom, of an
  // element that can invoke commands, else "".
  std::u16string Command() const;
  // Blink's commandForElement(), which a command's activation reads, unlike
  // the element reflection of the bindings: the element that commandfor
  // names, or the one that its shadow root's reference target names, of an
  // element in a tree that is enabled and can invoke commands, else null.
  Element* ResolvedCommandForElement() const;
  // Blink's HandleCommandForActivation(): for a command that its target
  // takes, a trusted CommandEvent at the target, composed, whose source is
  // this element, then the target's built-in command, unless the event was
  // canceled or the command is custom. Returns whether a command ran.
  bool HandleCommandForActivation();
  // Blink's IsValidBuiltinCommand() and HandleCommandInternal(): the popover
  // commands, for a popover, which show and hide it with their beforetoggle
  // and toggle events, whose source is the invoker. A dialog adds its own.
  // HandleCommandInternal() returns whether the command did anything.
  virtual bool IsValidBuiltinCommand(HTMLElement& invoker,
                                     CommandEventType command);
  virtual bool HandleCommandInternal(HTMLElement& invoker,
                                     CommandEventType command);

  // Whether ShadowRootReferenceTarget is on, as it is in Chrome 157, which
  // makes the events that a command's invoker causes composed.
  static bool ShadowRootReferenceTargetEnabled();

  // Whether it is interactive content, as Blink's IsInteractiveContent()
  // says, a click inside which leaves a label's control alone: an embed and
  // an iframe, which have no class of their own here, and the classes that
  // say so.
  virtual bool IsInteractiveContent() const;

  // Element's: the summary of its parent details, its first summary child,
  // is focusable, as Blink's HTMLSummaryElement is, and a disabled form
  // control is not.
  int32_t DefaultTabIndex() const override;
  FocusableState SupportsFocus() const override;

  // Node's: a summary has activation behaviour, as Blink's
  // HTMLSummaryElement has: a click on the main summary of a details element
  // opens or closes it, unless it was on a form control, a label, an embed or
  // an element with activation behaviour of its own in the summary.
  bool HasActivationBehavior() const override;
  void RunActivationBehavior(Event& event,
                             EventDispatchHandlingState* state) override;
  // Node's: Enter and Space click the main summary of a details element.
  void DefaultEventHandler(Event& event) override;

  // The form element that it belongs to, whose scope an event handler that a
  // content attribute set runs in, as Blink's HTMLElement::formOwner() gives
  // it: none but for a form-associated element, a form-associated custom
  // element's from its ElementInternals.
  virtual Element* FormOwner() const;
  // The listed element that it is (listed_element.h), or null: a
  // form-associated custom element's ElementInternals.
  virtual ListedElement* ToListedElementOrNull();
  // Whether it is a form-associated custom element: custom, of a definition
  // whose formAssociated is true, as Blink's IsFormAssociatedCustomElement()
  // says. Any other element costs the check of its custom element state.
  bool IsFormAssociatedCustomElement() const {
    return GetCustomElementState() == CustomElementState::kCustom &&
           HasFormAssociatedDefinition();
  }
  // Node's: a form-associated custom element is disabled as its
  // ElementInternals says, as Blink's HTMLElement says.
  bool IsDisabledFormControl() const override;
  // Whether it is a form control, as Blink's IsFormControlElement() says,
  // which inherits autocorrect from its form owner.
  virtual bool IsFormControlElement() const;
  // Its nearest form ancestor, of the HTML namespace, up to its tree's root,
  // as Blink's FindFormAncestor() finds it.
  HTMLFormElement* FindFormAncestor() const;
  // Whether a label can label it, as Blink's IsLabelable() says: an element
  // of a class that says so, or one whose shadow root's reference target
  // names one that is, or a form-associated custom element.
  virtual bool IsLabelable() const;
  // Whether a button of the mouse holds down a label that labels it, as Blink's
  // HasActiveLabel() finds it.
  bool HasActiveLabel() const;
  // The labels that label it, a live list (labels_node_list.h), or null for
  // an element that a label cannot label, as Blink's labels() gives them.
  NodeList* Labels();
  // The used autocorrection state: off for a URL, email or password input,
  // else its autocorrect attribute's, else its form owner's for a form
  // control, else on, as Blink's autocorrect() says.
  bool Autocorrect() const;
  void SetAutocorrect(bool enable);

  // Element's: an event handler content attribute, such as onclick, sets the
  // handler, as Blink's HTMLElement::ParseAttribute() does, and the popover
  // attribute makes it a popover or not.
  void AttributeChanged(const QualifiedName& name,
                        const std::u16string* old_value,
                        const std::u16string* new_value) override;

  // Node's: the nonce hides as the element goes into a tree, and a popover
  // that leaves the document hides, with no event. A form-associated custom
  // element's ElementInternals hears of each, and of its disabled and form
  // attributes, as a listed element.
  InsertionNotificationRequest InsertedInto(Node& insertion_point) override;
  void RemovedFrom(Node& insertion_point) override;
  void DidMoveToNewDocument(Document& old_document) override;

  // attachInternals(), with Blink's checks: a custom element of its local
  // name's definition, which allows them, gets its ElementInternals once,
  // from its constructor or later. The options are of a feature that is off,
  // ElementInternalsBehaviors, and change nothing.
  ElementInternals* AttachInternals(
      const std::optional<bindings::AttachInternalsOptions>& options,
      bindings::ExceptionState& exception_state);
  // Its ElementInternals, which attachInternals() gives, or which a
  // form-associated custom element makes for itself, or null.
  ElementInternals* GetElementInternals() const { return internals_.Get(); }
  // Blink's EnsureElementInternals(): made once, for attachInternals() and
  // for a form-associated custom element.
  ElementInternals& EnsureElementInternals();

  void Trace(cppgc::Visitor* visitor) const override;

 protected:
  // Element's: the copy's event handler content attributes set handlers, as
  // Blink's CloneAttributesFrom() runs them through AttributeChanged().
  void DidCloneAttributes() override;

  // The window's event whose handler the content attribute `name` sets in
  // place of the element's, as a body's and a frameset's do, or empty.
  virtual std::u16string_view WindowEventNameForAttributeName(
      const QualifiedName& name) const;

  // Blink's HandleKeyboardActivation(), for a button and a summary: Enter's
  // keypress clicks it, and Space holds it down until its keyup, which clicks
  // it. Returns whether `event` was one of theirs.
  bool HandleKeyboardActivation(Event& event);

 private:
  // The handler that the event handler content attribute `name` sets, with
  // `value`, null for none.
  void ParseEventHandlerAttribute(const QualifiedName& name,
                                  const std::u16string* value);
  // Whether it is a summary that is the first summary child of a details
  // element, as Blink's IsMainSummary() says.
  bool IsMainSummary() const;
  // Whether its definition's formAssociated is true.
  bool HasFormAssociatedDefinition() const;
  // A form-associated custom element's ElementInternals hears of a change of
  // its disabled or form attribute, as Blink's AttributeChanged() and
  // OnFormAttrChanged() tell it.
  void FormAssociatedAttributeChanged(const QualifiedName& name,
                                      const std::u16string* old_value,
                                      const std::u16string* new_value);

  enum class PopoverTriggerAction { kShow, kHide, kToggle };
  // Blink's IsPopoverReady(): whether it can be shown or hidden now, or else
  // an exception for one of the reasons that throw.
  bool IsPopoverReady(PopoverTriggerAction action,
                      bindings::ExceptionState* exception_state,
                      bool include_event_handler_text,
                      Document* expected_document) const;
  // Blink's UpdatePopoverAttribute(): a change of type hides it, and no valid
  // value leaves it no popover.
  void UpdatePopoverAttribute(const std::u16string* value);
  // Blink's SetPopoverFocusOnShow(): a dialog runs the dialog focusing steps;
  // any other popover gives the focus to itself if it has autofocus, or else
  // to its autofocus delegate, and the autofocus candidates go, or leaves the
  // focus where it is if it has neither.
  void SetPopoverFocusOnShow();

  cppgc::Member<PopoverData> popover_data_;
  cppgc::Member<ElementInternals> internals_;
  // Whether attachInternals() gave the ElementInternals, which it gives once.
  bool did_attach_internals_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_ELEMENT_H_
