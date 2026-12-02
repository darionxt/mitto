#include "mitto/dom/html_input_element.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/notreached.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/known_gap.h"
#include "mitto/bindings/v8_html_input_element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_dispatcher.h"
#include "mitto/dom/form_control_attributes.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/listed_element.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-value.h"

namespace mitto {

namespace {

// What a click's legacy-pre-activation behaviour hands to the rest of it, as
// Blink's ClickHandlingState: the checkedness and the indeterminate flag
// before it, and the radio button of the group that was checked.
class ClickHandlingState final : public EventDispatchHandlingState {
 public:
  void Trace(cppgc::Visitor* visitor) const override {
    EventDispatchHandlingState::Trace(visitor);
    visitor->Trace(checked_radio_button);
  }

  bool checked = false;
  bool indeterminate = false;
  cppgc::Member<HTMLInputElement> checked_radio_button;
};

// Fires a trusted event that bubbles, as Blink's Event::CreateBubble() and
// DispatchScopedEvent() do.
void FireBubblingEvent(Node& target,
                       const std::u16string& type,
                       bool composed) {
  bindings::EventInit init;
  init.bubbles = true;
  init.composed = composed;
  const cppgc::Persistent<Event> event(Event::Create(type, init));
  event->SetTrusted(true);
  target.DispatchEvent(event.Get());
}

// Blink's GetName(): the name attribute of no namespace, or none.
std::optional<std::u16string_view> NameOf(const Element& element) {
  const std::u16string* const name = element.FindAttribute(u"name");
  return name ? std::optional<std::u16string_view>(*name) : std::nullopt;
}

}  // namespace

// static
HTMLInputElement* HTMLInputElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLInputElement>(document);
}

HTMLInputElement::HTMLInputElement(Document& document)
    : HTMLFormControlElement(document, u"input") {}

const bindings::WrapperTypeInfo* HTMLInputElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLInputElement::kWrapperTypeInfo;
}

void HTMLInputElement::Trace(cppgc::Visitor* visitor) const {
  HTMLFormControlElement::Trace(visitor);
  visitor->Trace(radio_button_group_form_);
}

bool HTMLInputElement::Checked() const {
  if (!dirty_checkedness_) {
    return HasAttribute(u"checked");
  }
  return is_checked_;
}

void HTMLInputElement::SetChecked(bool checked) {
  // Blink's HTMLInputElement::SetChecked(): dirty, also when it stays.
  const bool was_checked = Checked();
  dirty_checkedness_ = true;
  is_checked_ = checked;
  if (was_checked == checked || !checked ||
      GetCheckableType() != CheckableType::kRadio) {
    return;
  }
  UncheckOthersOfRadioButtonGroup();
}

void HTMLInputElement::UncheckOthersOfRadioButtonGroup() {
  for (HTMLInputElement* other : RadioButtonGroup()) {
    if (other != this && other->Checked()) {
      other->SetChecked(false);
    }
  }
}

void HTMLInputElement::AddToRadioButtonGroup() {
  if (GetCheckableType() != CheckableType::kRadio ||
      !(FormOwner() || IsConnected())) {
    return;
  }
  in_radio_button_group_ = true;
  // RadioButtonGroupScope::AddButton(): the form keeps it among its radio
  // buttons while it is the form owner.
  HTMLFormElement* const form = Form();
  if (form && radio_button_group_form_ != form) {
    if (radio_button_group_form_) {
      radio_button_group_form_->RemoveRadioButton(*this);
    }
    form->AddRadioButton(*this);
    radio_button_group_form_ = form;
  }
  // RadioButtonGroup::Add(): a checked radio button becomes the group's
  // checked one.
  if (Checked()) {
    UncheckOthersOfRadioButtonGroup();
  }
}

Node::InsertionNotificationRequest HTMLInputElement::InsertedInto(
    Node& insertion_point) {
  // Blink's InsertedInto(): one of no form joins the group of the tree it is
  // now connected to, in tree order, so the last checked radio button of an
  // insertion stays checked. One with a form joined the form's group as the
  // form became its owner (DidChangeForm()).
  const InsertionNotificationRequest request =
      HTMLFormControlElement::InsertedInto(insertion_point);
  if (insertion_point.IsConnected() && !Form()) {
    AddToRadioButtonGroup();
  }
  return request;
}

void HTMLInputElement::RemovedFrom(Node& insertion_point) {
  // Blink's RemovedFrom(): one of no form leaves the group of the tree it
  // was connected to, and the form owner's change takes it out of its form's
  // (WillChangeForm()), unless its form left with it.
  if (insertion_point.IsConnected() && !Form()) {
    RemoveFromRadioButtonGroup();
  }
  HTMLFormControlElement::RemovedFrom(insertion_point);
}

void HTMLInputElement::RemoveFromRadioButtonGroup() {
  in_radio_button_group_ = false;
  if (radio_button_group_form_) {
    radio_button_group_form_->RemoveRadioButton(*this);
    radio_button_group_form_ = nullptr;
  }
}

void HTMLInputElement::WillChangeForm() {
  RemoveFromRadioButtonGroup();
  HTMLFormControlElement::WillChangeForm();
}

void HTMLInputElement::DidChangeForm() {
  HTMLFormControlElement::DidChangeForm();
  AddToRadioButtonGroup();
}

bool HTMLInputElement::IsEnumeratable() const {
  return Type() != u"image";
}

bool HTMLInputElement::IsLabelable() const {
  return Type() != u"hidden";
}

std::u16string HTMLInputElement::DefaultOnValue() const {
  const std::u16string* const value = FindAttribute(u"value");
  return value ? *value : std::u16string(u"on");
}

void HTMLInputElement::AttributeChanged(const QualifiedName& name,
                                        const std::u16string* old_value,
                                        const std::u16string* new_value) {
  HTMLFormControlElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"checked") {
    // ParseAttribute(): the attribute sets a checkedness that is not dirty,
    // which Checked() reads from it, and a radio button that it checks
    // unchecks the others of its group, those of its tree too when it has
    // no form and is not connected.
    if (!dirty_checkedness_ && new_value && !old_value &&
        GetCheckableType() == CheckableType::kRadio) {
      UncheckOthersOfRadioButtonGroup();
    }
  } else if (name.local_name == u"name" || name.local_name == u"type") {
    if (name.local_name == u"type") {
      UpdateHasBeenPasswordField();
    }
    // ParseAttribute() and UpdateType(): it leaves its group for the one of
    // its new name or type.
    RemoveFromRadioButtonGroup();
    AddToRadioButtonGroup();
  }
}

int32_t HTMLInputElement::DefaultTabIndex() const {
  return 0;
}

Node* HTMLInputElement::CloneWithoutChildren(Document& document) const {
  Node* const copy = HTMLFormControlElement::CloneWithoutChildren(document);
  // The copy has the same name in the same namespace, so it is an input
  // element too.
  auto* const input = static_cast<HTMLInputElement*>(copy);
  input->is_checked_ = Checked();
  input->dirty_checkedness_ = dirty_checkedness_;
  input->is_indeterminate_ = is_indeterminate_;
  // Blink's copy takes its type from the attribute, not the history.
  input->UpdateHasBeenPasswordField();
  return copy;
}

std::u16string HTMLInputElement::Type() const {
  // Blink's InputType::NormalizeTypeName().
  static constexpr std::u16string_view kTypes[] = {
      u"button", u"checkbox", u"color",  u"date",  u"datetime-local",
      u"email",  u"file",     u"hidden", u"image", u"month",
      u"number", u"password", u"radio",  u"range", u"reset",
      u"search", u"submit",   u"tel",    u"time",  u"url",
      u"week",
  };
  // Blink's FastGetAttribute(): the attribute of no namespace, which one of
  // the same name in a namespace leaves alone.
  const std::u16string* const type = FindAttribute(u"type");
  if (!type) {
    return u"text";
  }
  const std::u16string lower = base::ToLowerASCII(*type);
  for (const std::u16string_view known : kTypes) {
    if (lower == known) {
      return lower;
    }
  }
  return u"text";
}

void HTMLInputElement::SetType(const std::u16string& type) {
  SetAttributeWithoutValidation(u"type", type);
}

void HTMLInputElement::UpdateHasBeenPasswordField() {
  // Blink's TextFieldInputType and its subclasses.
  static constexpr std::u16string_view kTextFieldTypes[] = {
      u"email", u"number", u"password", u"search", u"tel", u"text", u"url",
  };
  const std::u16string type = Type();
  const bool text_field =
      std::ranges::find(kTextFieldTypes, type) != std::end(kTextFieldTypes);
  has_been_password_field_ =
      text_field && (has_been_password_field_ || type == u"password");
}

HTMLInputElement::CheckableType HTMLInputElement::GetCheckableType() const {
  const std::u16string type = Type();
  if (type == u"checkbox") {
    return CheckableType::kCheckbox;
  }
  if (type == u"radio") {
    return CheckableType::kRadio;
  }
  return CheckableType::kOther;
}

std::vector<HTMLInputElement*> HTMLInputElement::RadioButtonGroup() {
  std::vector<HTMLInputElement*> group;
  const std::optional<std::u16string_view> name = NameOf(*this);
  if (!name || name->empty()) {
    group.push_back(this);
    return group;
  }
  const auto is_peer = [&name](const HTMLInputElement& input) {
    return input.GetCheckableType() == CheckableType::kRadio &&
           NameOf(input) == name;
  };
  if (HTMLFormElement* const form = Form()) {
    // RadioButtonGroupScope of the form: the radio buttons of the name that
    // have joined its groups, wherever they are, and this one, which the
    // parser may have associated before it joined.
    for (HTMLInputElement* const input : form->RadioButtons().ToVector()) {
      if (is_peer(*input)) {
        group.push_back(input);
      }
    }
    if (std::ranges::find(group, this) == group.end()) {
      group.push_back(this);
    }
    return group;
  }
  // Without a form or a connected tree, Blink's
  // RadioInputType::CheckedRadioButtonForGroup() walks the tree for the radio
  // buttons of the name that have no form either.
  const bool scoped = IsConnected();
  Node& root = TreeRoot();
  for (Node* node = &root; node; node = node->NextInTree(&root)) {
    if (!node->IsElementNode() ||
        !static_cast<Element*>(node)->HasHTMLTagName(u"input")) {
      continue;
    }
    auto* const input = static_cast<HTMLInputElement*>(node);
    if (is_peer(*input) && !input->FormOwner() &&
        (!scoped || input == this || input->in_radio_button_group_)) {
      group.push_back(input);
    }
  }
  return group;
}

HTMLInputElement* HTMLInputElement::CheckedRadioButtonForGroup() {
  if (Checked()) {
    return this;
  }
  for (HTMLInputElement* input : RadioButtonGroup()) {
    if (input->Checked()) {
      return input;
    }
  }
  return nullptr;
}

bool HTMLInputElement::HasActivationBehavior() const {
  // Every input element has activation behaviour in Blink, which for most
  // types comes with forms.
  return true;
}

EventDispatchHandlingState* HTMLInputElement::LegacyPreActivationBehavior(
    Event& event) {
  // Blink's: only for a click of a MouseEvent with the primary button.
  if (event.Type() != u"click" || !event.IsMouseEvent()) {
    return nullptr;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Local<v8::Value> button =
      bindings::EventOfInterfaceAttribute(isolate, event, "button");
  if (!button->IsNumber() || button.As<v8::Number>()->Value() != 0) {
    return nullptr;
  }
  switch (GetCheckableType()) {
    case CheckableType::kCheckbox: {
      // CheckboxInputType::LegacyPreActivationBehavior(): the checkedness
      // turns over and the indeterminate flag goes, for the listeners to see,
      // and a canceled click puts both back.
      auto* const state = bindings::MakeGarbageCollected<ClickHandlingState>();
      state->checked = Checked();
      state->indeterminate = is_indeterminate_;
      SetChecked(!state->checked);
      is_indeterminate_ = false;
      return state;
    }
    case CheckableType::kRadio: {
      // RadioInputType::LegacyPreActivationBehavior(): checked, with the one
      // of the group that was checked kept for a canceled click.
      auto* const state = bindings::MakeGarbageCollected<ClickHandlingState>();
      state->checked = Checked();
      state->checked_radio_button = CheckedRadioButtonForGroup();
      SetChecked(true);
      return state;
    }
    case CheckableType::kOther:
      return nullptr;
  }
  NOTREACHED();
}

void HTMLInputElement::RunActivationBehaviorBeforeDOMActivate(
    Event& event,
    EventDispatchHandlingState* handling_state) {
  if (!handling_state) {
    return;
  }
  const auto& state = static_cast<const ClickHandlingState&>(*handling_state);
  const bool canceled = event.DefaultPrevented() || event.DefaultHandled();
  // The input activation behaviour of the type it has now, which commits or
  // reverts what the click did, and marks it handled, so that no DOMActivate
  // follows.
  switch (GetCheckableType()) {
    case CheckableType::kCheckbox:
      if (canceled) {
        is_indeterminate_ = state.indeterminate;
        SetChecked(state.checked);
      } else {
        DispatchInputAndChangeEventIfNeeded();
      }
      break;
    case CheckableType::kRadio:
      if (canceled) {
        HTMLInputElement* const checked = state.checked_radio_button.Get();
        if (!checked) {
          SetChecked(false);
        } else if (checked->GetCheckableType() == CheckableType::kRadio &&
                   checked->FormOwner() == FormOwner() &&
                   NameOf(*checked) == NameOf(*this)) {
          checked->SetChecked(true);
        }
      } else if (state.checked != Checked()) {
        DispatchInputAndChangeEventIfNeeded();
      }
      break;
    case CheckableType::kOther:
      return;
  }
  event.SetDefaultHandled();
}

void HTMLInputElement::DispatchInputAndChangeEventIfNeeded() {
  if (!IsConnected()) {
    return;
  }
  // RadioInputType::ShouldSendChangeEventAfterCheckedChanged(): not for a
  // radio button that was unchecked.
  if (GetCheckableType() == CheckableType::kRadio && !Checked()) {
    return;
  }
  const cppgc::Persistent<HTMLInputElement> self(this);
  FireBubblingEvent(*this, u"input", /*composed=*/true);
  FireBubblingEvent(*this, u"change", /*composed=*/false);
}

namespace {

constexpr uint32_t kDefaultSize = 20;
constexpr uint32_t kMaxReflectedUnsigned = 0x7fffffff;

}  // namespace

uint32_t HTMLInputElement::Size() const {
  const std::u16string* const value = FindAttribute(u"size");
  const std::optional<uint32_t> size =
      value ? ParseHTMLNonNegativeInteger(*value) : std::nullopt;
  return size && *size && *size <= kMaxReflectedUnsigned ? *size : kDefaultSize;
}

void HTMLInputElement::SetSize(uint32_t size,
                               bindings::ExceptionState& exception_state) {
  if (!size) {
    exception_state.ThrowDOMException(
        "IndexSizeError", "The value provided is 0, which is an invalid size.");
    return;
  }
  SetReflectedUnsignedIntegerAttribute(
      u"size", size > kMaxReflectedUnsigned ? kDefaultSize : size);
}

int32_t HTMLInputElement::MaxLength() const {
  return TextControlMaxLength(*this);
}

void HTMLInputElement::SetMaxLength(int32_t length,
                                    bindings::ExceptionState& exception_state) {
  SetTextControlMaxLength(*this, length, exception_state);
}

int32_t HTMLInputElement::MinLength() const {
  return TextControlMinLength(*this);
}

void HTMLInputElement::SetMinLength(int32_t length,
                                    bindings::ExceptionState& exception_state) {
  SetTextControlMinLength(*this, length, exception_state);
}

std::u16string HTMLInputElement::FormAction() const {
  return FormActionOf(*this, u"formaction");
}

void HTMLInputElement::SetFormAction(const std::u16string& action) {
  SetAttributeWithoutValidation(u"formaction", action);
}

std::u16string HTMLInputElement::FormEnctype() const {
  return FormEnctypeOf(*this);
}

void HTMLInputElement::SetFormEnctype(const std::u16string& enctype) {
  SetAttributeWithoutValidation(u"formenctype", enctype);
}

std::u16string HTMLInputElement::FormMethod() const {
  return FormMethodOf(*this);
}

void HTMLInputElement::SetFormMethod(const std::u16string& method) {
  SetAttributeWithoutValidation(u"formmethod", method);
}

std::u16string HTMLInputElement::IDLExposedAutofillValue() const {
  return ExposedAutofillValue(*this, Type() == u"hidden");
}

void HTMLInputElement::SetIDLExposedAutofillValue(const std::u16string& value) {
  SetAttributeWithoutValidation(u"autocomplete", value);
}

uint32_t HTMLInputElement::Width() const {
  if (Type() != u"image") {
    return 0;
  }
  const std::u16string* const value = FindAttribute(u"width");
  return value ? ParseHTMLNonNegativeInteger(*value).value_or(0) : 0;
}

void HTMLInputElement::SetWidth(uint32_t width) {
  SetReflectedUnsignedIntegerAttribute(u"width", width);
}

uint32_t HTMLInputElement::Height() const {
  if (Type() != u"image") {
    return 0;
  }
  const std::u16string* const value = FindAttribute(u"height");
  return value ? ParseHTMLNonNegativeInteger(*value).value_or(0) : 0;
}

void HTMLInputElement::SetHeight(uint32_t height) {
  SetReflectedUnsignedIntegerAttribute(u"height", height);
}

}  // namespace mitto
