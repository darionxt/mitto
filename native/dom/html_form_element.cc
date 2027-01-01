// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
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
// Upstream: third_party/blink/renderer/core/html/forms/html_form_element.cc

#include "mitto/dom/html_form_element.h"

#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_form_element.h"
#include "mitto/dom/content_security_policy.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/form_data.h"
#include "mitto/dom/form_data_event.h"
#include "mitto/dom/form_submission.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_dialog_element.h"
#include "mitto/dom/html_form_control_element.h"
#include "mitto/dom/html_form_controls_collection.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/mixed_content_checker.h"
#include "mitto/dom/navigation_client.h"
#include "mitto/dom/node_list.h"
#include "mitto/dom/node_lists_node_data.h"
#include "mitto/dom/remote_window.h"
#include "mitto/dom/sandbox_flags.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/submit_event.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/window.h"
#include "url/url_constants.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

const Node& HighestAncestorOrSelf(const Node& node) {
  const Node* highest = &node;
  while (const Node* const parent = highest->ParentNode()) {
    highest = parent;
  }
  return *highest;
}

namespace {

// CollectListedElements(): the listed elements under `root`, not in shadow
// trees, whose form owner is `form`, in tree order.
void CollectListedElements(const Node& root,
                           const HTMLFormElement& form,
                           HeapVector<ListedElement>& elements) {
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (!node->IsElementNode()) {
      continue;
    }
    ListedElement* const listed =
        ListedElement::From(static_cast<Element&>(*node));
    if (listed && listed->Form() == &form) {
      elements.push_back(listed);
    }
  }
}

// CollectListedElementsForReferenceTarget(): the same, also in the shadow
// tree of each host whose reference target is `form`, right after the host.
void CollectListedElementsForReferenceTarget(
    const Node& root,
    const HTMLFormElement& form,
    HeapVector<ListedElement>& elements) {
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (!node->IsElementNode()) {
      continue;
    }
    auto& element = static_cast<Element&>(*node);
    ListedElement* const listed = ListedElement::From(element);
    if (listed && listed->Form() == &form) {
      elements.push_back(listed);
    }
    if (ShadowRoot* const shadow_root = element.GetShadowRoot();
        shadow_root && element.GetShadowReferenceTarget() == &form) {
      CollectListedElementsForReferenceTarget(*shadow_root, form, elements);
    }
  }
}

// CollectImageElements(): the images under `root` whose form owner is
// `form`.
void CollectImageElements(const Node& root,
                          const HTMLFormElement& form,
                          HeapVector<HTMLImageElement>& images) {
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (node->IsElementNode() &&
        static_cast<Element*>(node)->HasHTMLTagName(u"img")) {
      auto* const image = static_cast<HTMLImageElement*>(node);
      if (image->FormOwner() == &form) {
        images.push_back(image);
      }
    }
  }
}

}  // namespace

// static
HTMLFormElement* HTMLFormElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLFormElement>(document);
}

HTMLFormElement::HTMLFormElement(Document& document)
    : HTMLElement(document, u"form") {}

HTMLFormElement::~HTMLFormElement() = default;

const bindings::WrapperTypeInfo* HTMLFormElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLFormElement::kWrapperTypeInfo;
}

Element::NamedItemType HTMLFormElement::GetNamedItemType() const {
  return NamedItemType::kName;
}

void HTMLFormElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  visitor->Trace(elements_);
  visitor->Trace(listed_elements_);
  visitor->Trace(image_elements_);
  visitor->Trace(past_name_elements_);
  visitor->Trace(radio_buttons_);
  visitor->Trace(last_submission_window_);
}

std::u16string HTMLFormElement::Method() const {
  const std::u16string* const value = FindAttribute(u"method");
  return std::u16string(ParseFormMethod(value ? *value : u""));
}

void HTMLFormElement::SetMethod(const std::u16string& method) {
  SetAttributeWithoutValidation(u"method", method);
}

std::u16string HTMLFormElement::Enctype() const {
  const std::u16string* const value = FindAttribute(u"enctype");
  return std::u16string(ParseFormEncodingType(value ? *value : u""));
}

void HTMLFormElement::SetEnctype(const std::u16string& enctype) {
  SetAttributeWithoutValidation(u"enctype", enctype);
}

void HTMLFormElement::AttributeChanged(const QualifiedName& name,
                                       const std::u16string* old_value,
                                       const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri || name.local_name != u"action") {
    return;
  }
  Document& document = GetDocument();
  Window* const window = document.DefaultView();
  if (!window || (window->InsecureRequestPolicy() & kUpgradeInsecureRequests)) {
    return;
  }
  const std::u16string_view action =
      new_value ? StripHTMLSpaces(*new_value) : std::u16string_view();
  MixedContentChecker::IsMixedFormAction(
      *window,
      document.CompleteUrl(action.empty()
                               ? std::u16string_view(document.UrlForBinding())
                               : action),
      ContentSecurityPolicy::ReportingDisposition::kReport);
}

std::u16string HTMLFormElement::Action() const {
  return FormActionOf(*this, u"action");
}

void HTMLFormElement::SetAction(const std::u16string& action) {
  SetAttributeWithoutValidation(u"action", action);
}

HTMLFormControlsCollection* HTMLFormElement::Elements() {
  if (!elements_) {
    elements_ = HTMLFormControlsCollection::Create(*this);
  }
  return elements_.Get();
}

int32_t HTMLFormElement::Length() {
  // The collection's, which it keeps until a tree changes.
  return static_cast<int32_t>(Elements()->Length());
}

Element* HTMLFormElement::AnonymousIndexedGetter(uint32_t index) {
  return Elements()->Item(index);
}

const Node& HTMLFormElement::ListedElementsScope() const {
  const Node* scope = this;
  if (has_elements_associated_by_parser_) {
    scope = &HighestAncestorOrSelf(*this);
  }
  if (IsConnected() && has_elements_associated_by_form_attribute_) {
    scope = &EventPath::TreeScopeRootOf(*this);
  }
  return *scope;
}

const Node* HTMLFormElement::ReferenceTargetScope() const {
  // GetReferenceTargetScope(): the tree of each host whose reference target
  // it is, outwards.
  const Node* scope = nullptr;
  for (Element* host = OwnerShadowHost();
       host && host->GetShadowReferenceTarget() == this;
       host = host->OwnerShadowHost()) {
    scope = &EventPath::TreeScopeRootOf(*host);
  }
  return scope;
}

const HeapVector<ListedElement>& HTMLFormElement::ListedElements() const {
  if (listed_elements_version_ != DomTreeVersion()) {
    listed_elements_.clear();
    if (const Node* const scope = ReferenceTargetScope()) {
      CollectListedElementsForReferenceTarget(*scope, *this, listed_elements_);
    } else {
      CollectListedElements(ListedElementsScope(), *this, listed_elements_);
    }
    listed_elements_version_ = DomTreeVersion();
  }
  return listed_elements_;
}

void HTMLFormElement::AddRadioButton(HTMLInputElement& input) {
  RadioButtonChanged();
  const std::u16string* const name = input.FindAttribute(u"name");
  input.radio_button_group_name_ = name ? *name : std::u16string();
  input.radio_button_place_ = radio_buttons_.size();
  radio_buttons_.push_back(&input);
  std::vector<size_t>& places =
      radio_button_places_[input.radio_button_group_name_];
  input.radio_button_group_slot_ = places.size();
  places.push_back(input.radio_button_place_);
}

void HTMLFormElement::RemoveRadioButton(HTMLInputElement& input) {
  RadioButtonChanged();
  // In its group's places, the last of the group takes its slot.
  const auto found = radio_button_places_.find(input.radio_button_group_name_);
  CHECK(found != radio_button_places_.end());
  std::vector<size_t>& places = found->second;
  HTMLInputElement* const moved_in_group = radio_buttons_[places.back()];
  places[input.radio_button_group_slot_] = places.back();
  moved_in_group->radio_button_group_slot_ = input.radio_button_group_slot_;
  places.pop_back();
  if (places.empty()) {
    radio_group_states_.erase(found->first);
    radio_button_places_.erase(found);
  }
  // Among all of them, the last radio button takes its place.
  HTMLInputElement* const last = radio_buttons_.back();
  if (last != &input) {
    radio_buttons_.set(input.radio_button_place_, last);
    radio_button_places_.find(last->radio_button_group_name_)
        ->second[last->radio_button_group_slot_] = input.radio_button_place_;
    last->radio_button_place_ = input.radio_button_place_;
  }
  radio_buttons_.pop_back();
}

HTMLFormElement::RadioGroupState HTMLFormElement::GetRadioGroupState(
    std::u16string_view name) const {
  auto found = radio_group_states_.find(name);
  if (found == radio_group_states_.end()) {
    found = radio_group_states_
                .emplace(std::u16string(name),
                         std::pair<uint64_t, RadioGroupState>())
                .first;
  }
  auto& [version, state] = found->second;
  if (version != radio_buttons_version_) {
    state = RadioGroupState();
    for (const HTMLInputElement* const button : RadioButtonsNamed(name)) {
      state.has_required |= button->FindAttribute(u"required") != nullptr;
      state.has_checked |= button->Checked();
    }
    version = radio_buttons_version_;
  }
  return state;
}

HeapValueVector<cppgc::Member<HTMLInputElement>>
HTMLFormElement::RadioButtonsNamed(std::u16string_view name) const {
  HeapValueVector<cppgc::Member<HTMLInputElement>> buttons;
  const auto found = radio_button_places_.find(name);
  if (found != radio_button_places_.end()) {
    for (const size_t place : found->second) {
      buttons.push_back(radio_buttons_[place]);
    }
  }
  return buttons;
}

HTMLInputElement* HTMLFormElement::LastFocusedRadioButton(
    std::u16string_view name) const {
  const auto found = radio_button_places_.find(name);
  if (found == radio_button_places_.end()) {
    return nullptr;
  }
  HTMLInputElement* const first = radio_buttons_[found->second.front()];
  return first->is_last_focused_radio_button_ ? first : nullptr;
}

void HTMLFormElement::MoveRadioButtonToFront(HTMLInputElement& input) {
  const auto found = radio_button_places_.find(input.radio_button_group_name_);
  CHECK(found != radio_button_places_.end());
  std::vector<size_t>& places = found->second;
  HTMLInputElement* const first = radio_buttons_[places.front()];
  std::swap(places.front(), places[input.radio_button_group_slot_]);
  std::swap(first->radio_button_group_slot_, input.radio_button_group_slot_);
}

const HeapVector<HTMLImageElement>& HTMLFormElement::ImageElements() const {
  if (image_elements_version_ != DomTreeVersion()) {
    image_elements_.clear();
    CollectImageElements(has_elements_associated_by_parser_
                             ? HighestAncestorOrSelf(*this)
                             : static_cast<const Node&>(*this),
                         *this, image_elements_);
    image_elements_version_ = DomTreeVersion();
  }
  return image_elements_;
}

void HTMLFormElement::Associate(ListedElement& element) {
  // The elements found before go, so that the list keeps none that left.
  listed_elements_version_.reset();
  listed_elements_.clear();
  if (elements_) {
    elements_->InvalidateFormControls();
  }
  if (element.ToHTMLElement().FindAttribute(u"form")) {
    has_elements_associated_by_form_attribute_ = true;
  }
}

void HTMLFormElement::Disassociate(ListedElement& element) {
  listed_elements_version_.reset();
  listed_elements_.clear();
  if (elements_) {
    elements_->InvalidateFormControls();
  }
  RemoveFromPastNamesMap(element.ToHTMLElement());
}

void HTMLFormElement::Associate(HTMLImageElement& image) {
  image_elements_version_.reset();
  image_elements_.clear();
  if (elements_) {
    elements_->InvalidateFormControls();
  }
}

void HTMLFormElement::Disassociate(HTMLImageElement& image) {
  image_elements_version_.reset();
  image_elements_.clear();
  if (elements_) {
    elements_->InvalidateFormControls();
  }
  RemoveFromPastNamesMap(image);
}

void HTMLFormElement::DidAssociateByParser() {
  if (!did_finish_parsing_children_) {
    return;
  }
  has_elements_associated_by_parser_ = true;
}

NodeList* HTMLFormElement::GetRadioNodeList(const std::u16string& name,
                                            bool only_match_images) {
  return EnsureNodeLists().RadioNodeList(*this, name, only_match_images);
}

void HTMLFormElement::RemovedFrom(Node& insertion_point) {
  // The elements that a form attribute associated hear of it through the
  // observers of its ID. Those that the parser associated, which may be in
  // the tree it left or in its own, lose it unless they are in its tree
  // still, as Blink's RemovedFrom() collects them from both.
  if (has_elements_associated_by_parser_) {
    const Node& root = HighestAncestorOrSelf(*this);
    for (const Node* const tree :
         {&HighestAncestorOrSelf(insertion_point), &root}) {
      HeapVector<ListedElement> elements;
      CollectListedElements(*tree, *this, elements);
      for (ListedElement* const element : elements.ToVector()) {
        element->FormRemovedFromTree(root);
      }
      HeapVector<HTMLImageElement> images;
      CollectImageElements(*tree, *this, images);
      for (HTMLImageElement* const image : images.ToVector()) {
        image->FormRemovedFromTree(root);
      }
    }
  }
  HTMLElement::RemovedFrom(insertion_point);
}

Element* HTMLFormElement::ElementFromPastNamesMap(
    const std::u16string& name) const {
  if (name.empty()) {
    return nullptr;
  }
  const auto found = past_names_.find(name);
  return found != past_names_.end() ? past_name_elements_[found->second]
                                    : nullptr;
}

void HTMLFormElement::AddToPastNamesMap(Element* element,
                                        const std::u16string& name) {
  if (name.empty()) {
    return;
  }
  if (const auto found = past_names_.find(name); found != past_names_.end()) {
    past_name_elements_.set(found->second, element);
    return;
  }
  past_names_.emplace(name, past_name_elements_.size());
  past_name_elements_.push_back(element);
}

void HTMLFormElement::RemoveFromPastNamesMap(const Element& element) {
  // An element may have several names: each that names it goes, as Blink
  // nulls the map's values.
  for (size_t i = 0; i < past_name_elements_.size(); ++i) {
    if (past_name_elements_[i] == &element) {
      past_name_elements_.set(i, nullptr);
    }
  }
}

HeapValueVector<cppgc::Member<Element>> HTMLFormElement::GetNamedElements(
    const std::u16string& name) {
  HeapValueVector<cppgc::Member<Element>> named_items =
      Elements()->NamedItems(name);
  Element* const element_from_past = ElementFromPastNamesMap(name);
  if (!named_items.empty() && named_items.front() != element_from_past) {
    AddToPastNamesMap(named_items.front(), name);
  } else if (element_from_past && named_items.empty()) {
    named_items.push_back(element_from_past);
  }
  return named_items;
}

bindings::ScriptWrappable* HTMLFormElement::AnonymousNamedGetter(
    const std::u16string& name) {
  // GetNamedElements() runs twice, as in Blink, the first time for the past
  // names map's update.
  if (GetNamedElements(name).empty()) {
    return nullptr;
  }
  const HeapValueVector<cppgc::Member<Element>> elements =
      GetNamedElements(name);
  if (elements.size() == 1) {
    return elements[0].Get();
  }
  const bool only_match_images = elements.front()->HasHTMLTagName(u"img");
  return GetRadioNodeList(name, only_match_images);
}

bool HTMLFormElement::NamedPropertyQuery(const std::u16string& name) {
  // HasNamedElements().
  return !Elements()->NamedItems(name).empty() || ElementFromPastNamesMap(name);
}

bool HTMLFormElement::CheckValidity() {
  return !CheckInvalidControlsAndCollectUnhandled(nullptr);
}

bool HTMLFormElement::ReportValidity() {
  return ValidateInteractively();
}

bool HTMLFormElement::IsValidElement() const {
  for (ListedElement* const element : ListedElements().ToVector()) {
    if (!element->IsNotCandidateOrValid()) {
      return false;
    }
  }
  return true;
}

void HTMLFormElement::HandleLocalEvents(Event& event) {
  EventTarget* const target = event.Target();
  Node* const target_node = target ? target->ToNode() : nullptr;
  if (event.EventPhase() != static_cast<uint16_t>(Event::Phase::kCapturing) &&
      target_node && target_node != this &&
      (event.Type() == u"submit" || event.Type() == u"reset")) {
    event.StopPropagation();
    return;
  }
  HTMLElement::HandleLocalEvents(event);
}

void HTMLFormElement::Reset() {
  // Blink's needs the document's frame, which a document of no window lacks,
  // and so does the window of a removed frame.
  const Window* const window = GetDocument().DefaultView();
  if (is_in_reset_function_ || !window || window->LostFrame()) {
    return;
  }
  is_in_reset_function_ = true;
  bindings::EventInit init;
  init.bubbles = true;
  init.cancelable = true;
  Event* const event = Event::Create(u"reset", init);
  event->SetTrusted(true);
  if (!DispatchEvent(event)) {
    is_in_reset_function_ = false;
    return;
  }
  // A copy, since a reset can change the tree.
  std::vector<cppgc::Persistent<ListedElement>> elements;
  for (ListedElement* const element : ListedElements().ToVector()) {
    elements.emplace_back(element);
  }
  {
    RadioButtonResetScope radio_button_reset_scope(*this);
    for (const cppgc::Persistent<ListedElement>& element : elements) {
      HTMLElement& html_element = element->ToHTMLElement();
      if (element->IsElementInternals()) {
        custom_element::EnqueueFormResetCallback(html_element);
      } else if (html_element.IsFormControlElement()) {
        static_cast<HTMLFormControlElement&>(html_element).Reset();
      }
    }
  }
  is_in_reset_function_ = false;
}

FormData* HTMLFormElement::ConstructEntryList(HTMLFormControlElement* submitter,
                                              std::string_view encoding) {
  if (is_constructing_entry_list_) {
    return nullptr;
  }
  FormData* const form_data = FormData::Create();
  form_data->SetEncoding(std::string(encoding));
  const base::AutoReset<bool> entry_list_scope(&is_constructing_entry_list_,
                                               true);
  if (submitter) {
    submitter->SetActivatedSubmit(true);
  }
  // A copy, since an element's entries can change the tree.
  std::vector<cppgc::Persistent<ListedElement>> elements;
  for (ListedElement* const element : ListedElements().ToVector()) {
    elements.emplace_back(element);
  }
  {
    // Not const: DirectionForFormData() fills it through Current().
    DirectionForFormDataScope direction_scope;
    for (const cppgc::Persistent<ListedElement>& element : elements) {
      if (!element->ToHTMLElement().IsDisabledFormControl()) {
        element->AppendToFormData(*form_data);
      }
    }
  }
  FormDataEvent* const event = FormDataEvent::Create(*form_data);
  event->SetTrusted(true);
  DispatchEvent(event);
  if (submitter) {
    submitter->SetActivatedSubmit(false);
  }
  return form_data;
}

namespace {

// KURL::ElidedString(): a URL longer than 1024 characters keeps its first
// 511 and its last 510, with "..." between them.
std::string ElidedUrl(std::string_view spec) {
  if (spec.size() <= 1024) {
    return std::string(spec);
  }
  return base::StrCat(
      {spec.substr(0, 511), "...", spec.substr(spec.size() - 510)});
}

}  // namespace

void HTMLFormElement::SubmitFromJavaScript() {
  ScheduleFormSubmission(/*event=*/nullptr, /*submitter=*/nullptr);
}

void HTMLFormElement::RequestSubmit(HTMLElement* submitter,
                                    bindings::ExceptionState& exception_state) {
  HTMLFormControlElement* control = nullptr;
  if (submitter) {
    if (submitter->IsFormControlElement()) {
      control = static_cast<HTMLFormControlElement*>(submitter);
    }
    if (!control || !control->CanBeSuccessfulSubmitButton()) {
      exception_state.ThrowTypeError(
          "The specified element is not a submit button.");
      return;
    }
    if (control->Form() != this) {
      exception_state.ThrowDOMException(
          "NotFoundError",
          "The specified element is not owned by this form element.");
      return;
    }
  }
  PrepareForSubmission(/*event=*/nullptr, control);
}

bool HTMLFormElement::ValidateInteractively() {
  ListedElement::List unhandled_invalid_controls;
  if (CheckInvalidControlsAndCollectUnhandled(&unhandled_invalid_controls) ==
      0) {
    return true;
  }
  // Whether each can have the focus needs the layout.
  GetDocument().UpdateStyleAndLayout();
  for (const cppgc::Persistent<ListedElement>& unhandled :
       unhandled_invalid_controls) {
    if (unhandled->ValidationAnchorOrHostIsFocusable()) {
      unhandled->ShowValidationMessage();
      break;
    }
  }
  // The focus's listeners may have moved the form to another document.
  if (GetDocument().GetFrame()) {
    for (const cppgc::Persistent<ListedElement>& unhandled :
         unhandled_invalid_controls) {
      if (unhandled->ValidationAnchorOrHostIsFocusable()) {
        continue;
      }
      // Element::AddConsoleMessage(): its document's window, if any.
      Window* const window =
          unhandled->ToHTMLElement().GetDocument().DefaultView();
      if (!window) {
        continue;
      }
      const std::u16string* const name =
          unhandled->ToHTMLElement().FindAttribute(u"name");
      window->AddConsoleMessage(
          ConsoleLevel::kError,
          base::StrCat({"An invalid form control with name='",
                        name ? base::UTF16ToUTF8(*name) : std::string(),
                        "' is not focusable."}));
    }
  }
  return false;
}

void HTMLFormElement::SubmitImplicitly(Event& event,
                                       bool from_implicit_submission_trigger) {
  int submission_trigger_count = 0;
  for (ListedElement* const element : ListedElements().ToVector()) {
    HTMLElement& html_element = element->ToHTMLElement();
    if (!html_element.IsFormControlElement()) {
      continue;
    }
    auto& control = static_cast<HTMLFormControlElement&>(html_element);
    if (control.CanBeSuccessfulSubmitButton()) {
      if (control.IsSuccessfulSubmitButton()) {
        control.DispatchSimulatedClick(event);
        return;
      }
      if (from_implicit_submission_trigger) {
        // Default (submit) button is not activated; no implicit submission.
        return;
      }
    } else if (control.CanTriggerImplicitSubmission()) {
      ++submission_trigger_count;
    }
  }
  if (from_implicit_submission_trigger && submission_trigger_count == 1) {
    PrepareForSubmission(&event, nullptr);
  }
}

void HTMLFormElement::PrepareForSubmission(const Event* event,
                                           HTMLFormControlElement* submitter) {
  Document& document = GetDocument();
  Window* const window = document.DefaultView();
  if (!window || window->LostFrame() || is_submitting_ ||
      in_user_js_submit_event_) {
    return;
  }
  if (!IsConnected()) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "Form submission canceled because the form is not connected");
    return;
  }
  if (document.IsSandboxed(SandboxFlags::kForms)) {
    window->AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat(
            {"Blocked form submission to '",
             base::UTF16ToUTF8(FormSubmission::Attributes::Of(*this).action),
             "' because the form's frame is sandboxed and the "
             "'allow-forms' permission is not set."}));
    return;
  }

  const cppgc::Persistent<HTMLFormElement> self(this);
  const cppgc::Persistent<HTMLFormControlElement> submit_button(submitter);
  // Blink's check of a control that the end of the file closed is behind
  // UnclosedFormControlIsInvalid, experimental in Chrome 157.
  for (ListedElement* const element : ListedElements().ToVector()) {
    HTMLElement& html_element = element->ToHTMLElement();
    if (html_element.IsFormControlElement()) {
      auto& control = static_cast<HTMLFormControlElement&>(html_element);
      // After attempting form submission we have to make the controls start
      // matching :user-valid/:user-invalid.
      if (control.IsFormControlElementWithState()) {
        control.ForceUserValid();
      }
    }
  }
  bool should_submit = false;
  {
    const base::AutoReset<bool> submit_event_handler_scope(
        &in_user_js_submit_event_, true);
    const bool skip_validation =
        FindAttribute(u"novalidate") ||
        (submitter && submitter->FindAttribute(u"formnovalidate"));
    // Interactive validation must be done before dispatching the submit
    // event.
    if (skip_validation || ValidateInteractively()) {
      bindings::SubmitEventInit init;
      init.bubbles = true;
      init.cancelable = true;
      init.submitter = submitter;
      init.composed = submitter && ShadowRootReferenceTargetEnabled();
      SubmitEvent* const submit_event = SubmitEvent::Create(u"submit", init);
      submit_event->SetTrusted(true);
      should_submit = DispatchEvent(submit_event);
    }
  }
  if (!should_submit) {
    return;
  }
  // If this form already made a request to navigate another frame which is
  // still pending, then we should cancel that one.
  if (Window* const last = last_submission_window_.Get()) {
    last->CancelFormSubmission(last_submission_);
  }
  last_submission_window_ = nullptr;
  last_submission_ = 0;
  ScheduleFormSubmission(event, submit_button.Get());
}

void HTMLFormElement::SubmitDialog(const FormSubmission& form_submission) {
  for (Element* ancestor = ParentElement(); ancestor;
       ancestor = ancestor->ParentElement()) {
    if (ancestor->HasHTMLTagName(u"dialog")) {
      static_cast<HTMLDialogElement*>(ancestor)->Close(
          form_submission.Result());
      return;
    }
  }
}

void HTMLFormElement::ScheduleFormSubmission(
    const Event* event,
    HTMLFormControlElement* submitter) {
  Document& document = GetDocument();
  Window* const window = document.DefaultView();
  if (!window || window->LostFrame()) {
    return;
  }
  if (!IsConnected()) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "Form submission canceled because the form is not connected");
    return;
  }
  if (is_constructing_entry_list_) {
    window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "Form submission canceled because the form is constructing entry "
        "list");
    return;
  }
  if (is_submitting_) {
    return;
  }
  const cppgc::Persistent<HTMLFormElement> self(this);
  const base::AutoReset<bool> submit_scope(&is_submitting_, true);

  if (event && !submitter) {
    // In a case of implicit submission without a submit button, 'submit'
    // event handler might add a submit button. We search for a submit
    // button again.
    for (ListedElement* const listed_element : ListedElements().ToVector()) {
      HTMLElement& element = listed_element->ToHTMLElement();
      if (element.IsFormControlElement() &&
          static_cast<HTMLFormControlElement&>(element)
              .IsSuccessfulSubmitButton()) {
        submitter = static_cast<HTMLFormControlElement*>(&element);
        break;
      }
    }
  }

  const cppgc::Persistent<FormSubmission> form_submission(
      FormSubmission::Create(*this, event, submitter));
  if (!form_submission) {
    return;
  }
  // 'formdata' event handlers might disconnect the form, or move it into
  // another document, whose window submits it from here on, as Blink reads
  // GetDocument() again.
  Document& current_document = GetDocument();
  Window* const current_window = current_document.DefaultView();
  if (!current_window || current_window->LostFrame()) {
    return;
  }
  if (!IsConnected()) {
    current_window->AddConsoleMessage(
        ConsoleLevel::kWarning,
        "Form submission canceled because the form is not connected");
    return;
  }
  if (form_submission->Method() == FormSubmission::SubmitMethod::kDialog) {
    SubmitDialog(*form_submission);
    return;
  }
  const GURL& action = form_submission->Action();
  if (action.is_empty()) {
    return;
  }
  if (current_document.IsSandboxed(SandboxFlags::kForms)) {
    current_window->AddConsoleMessage(
        ConsoleLevel::kError,
        base::StrCat({"Blocked form submission to '",
                      ElidedUrl(action.possibly_invalid_spec()),
                      "' because the form's frame is sandboxed and the "
                      "'allow-forms' permission is not set."}));
    return;
  }
  const bool is_javascript = action.SchemeIs(url::kJavaScriptScheme);
  // For javascript URLs we need to do the CSP check for 'form-action' here.
  // All other schemes are checked in the browser.
  if (is_javascript &&
      !current_document.GetContentSecurityPolicy()->AllowFormAction(action)) {
    return;
  }
  // A mixed action, which the console warns of, goes all the same.
  MixedContentChecker::IsMixedFormAction(
      *current_window, action,
      ContentSecurityPolicy::ReportingDisposition::kReport);
  // Find the frame to navigate (if there's no target frame then the frame is
  // gone).
  const cppgc::Persistent<Window> target_window(
      form_submission->TargetWindow());
  if (!target_window) {
    return;
  }
  if (is_javascript) {
    // For javascript urls, don't post a task to execute the form submission
    // because we already get another task posted for it in
    // Document::ProcessJavascriptUrl.
    form_submission->Navigate();
    return;
  }
  // The form's frame's scheduler, for a target of another process, whose
  // frame is a remote one here.
  WindowTasks* tasks = current_window->GetTasks();
  if (IsInSameProcess(current_window->Process(), target_window->Process())) {
    if (Frame* const target_frame = target_window->GetFrame();
        target_frame && !target_frame->IsNavigationAllowed()) {
      return;
    }
    Document& target_document = target_window->GetDocument();
    // Cancel parsing if the form submission is targeted at this frame.
    if (target_window.Get() == current_window) {
      target_document.CancelParsing();
    }
    // Cancel pending javascript url navigations for the target frame. This
    // new form submission should take precedence over them.
    target_document.CancelPendingJavaScriptUrls();
    // Cancel any pre-existing attempt to navigate the target frame which was
    // already sent to the browser process so this form submission will take
    // precedence over it.
    if (NavigationClient* const client = target_window->GetNavigationClient()) {
      client->CancelClientNavigation();
    }
    // Its navigateerror listeners may have taken the target's frame away.
    if (target_window->LostFrame()) {
      return;
    }
    // Use the target frame's frame scheduler.
    tasks = target_window->GetTasks();
  }
  last_submission_window_ = target_window.Get();
  last_submission_ = target_window->ScheduleFormSubmission(
      tasks,
      base::BindOnce(&FormSubmission::Navigate,
                     cppgc::Persistent<FormSubmission>(form_submission.Get())));
}

int HTMLFormElement::CheckInvalidControlsAndCollectUnhandled(
    std::vector<cppgc::Persistent<ListedElement>>* unhandled_invalid_controls) {
  // Copy listedElements because event handlers called from
  // ListedElement::checkValidity() might change listed_elements.
  std::vector<cppgc::Persistent<ListedElement>> elements;
  for (ListedElement* const element : ListedElements().ToVector()) {
    elements.emplace_back(element);
  }
  int invalid_controls_count = 0;
  for (const cppgc::Persistent<ListedElement>& element : elements) {
    if (element->Form() != this) {
      continue;
    }
    // Blink's IsSubmittableElement(): every form control but a fieldset, and
    // a form-associated custom element's ElementInternals.
    HTMLElement& html_element = element->ToHTMLElement();
    const bool should_check_validity =
        element->IsElementInternals() ||
        (html_element.IsFormControlElement() &&
         !html_element.HasHTMLTagName(u"fieldset"));
    if (should_check_validity &&
        !element->CheckValidity(unhandled_invalid_controls) &&
        element->Form() == this) {
      ++invalid_controls_count;
    }
  }
  return invalid_controls_count;
}

}  // namespace mitto
