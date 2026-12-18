// Copyright 2016 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_definition.cc
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_construction_stack.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/script_custom_element_definition.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/script_custom_element_definition_builder.cc

#include "mitto/dom/custom_element_definition.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_element.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/custom_element_reactions.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/element_internals.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/html_unknown_element.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// Blink's CallbackMethodRetriever::GetFunctionOrUndefined(): `property` of
// `prototype`, which must be a function or undefined.
bool GetMethodOrUndefined(v8::Isolate* isolate,
                          v8::Local<v8::Object> prototype,
                          std::string_view property,
                          v8::Local<v8::Function>* method,
                          bindings::ExceptionState& exception_state) {
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  v8::Local<v8::Value> value;
  {
    bindings::TryRethrowScope rethrow(isolate, exception_state);
    if (!prototype
             ->Get(context, bindings::ToV8StringFromUtf8(isolate, property))
             .ToLocal(&value)) {
      return false;
    }
  }
  if (value->IsUndefined()) {
    return true;
  }
  if (!value->IsFunction()) {
    exception_state.ThrowTypeError(
        base::StrCat({"\"", property, "\" is not a function"}));
    return false;
  }
  *method = value.As<v8::Function>();
  return true;
}

// `constructor`[`property`], into `value`.
bool GetStaticProperty(v8::Isolate* isolate,
                       v8::Local<v8::Function> constructor,
                       std::string_view property,
                       v8::Local<v8::Value>* value,
                       bindings::ExceptionState& exception_state) {
  bindings::TryRethrowScope rethrow(isolate, exception_state);
  return constructor
      ->Get(isolate->GetCurrentContext(),
            bindings::ToV8StringFromUtf8(isolate, property))
      .ToLocal(value);
}

// A sequence<DOMString>.
bool ToStringSequence(v8::Isolate* isolate,
                      v8::Local<v8::Value> value,
                      std::vector<std::u16string>* strings,
                      bindings::ExceptionState& exception_state) {
  bool converted = true;
  const bool iterated = bindings::IterateSequence(
      isolate, value, exception_state,
      bindings::SequenceCapacity(bindings::IdlTypeKind::kDOMString, false),
      [&](v8::Local<v8::Value> item) {
        std::u16string string;
        bindings::TryRethrowScope rethrow(isolate, exception_state);
        if (!bindings::FromV8String(isolate, item, &string)) {
          converted = false;
          return false;
        }
        strings->push_back(std::move(string));
        return true;
      });
  return iterated && converted && !exception_state.HadException();
}

// Blink's ErrorMessageForConstructorResult().
std::string_view ErrorForConstructorResult(Element& element,
                                           Document& document,
                                           const QualifiedName& tag_name) {
  if (!element.attributes().empty()) {
    return "The result must not have attributes";
  }
  if (element.FirstChild()) {
    return "The result must not have children";
  }
  if (element.ParentNode()) {
    return "The result must not have a parent";
  }
  if (&element.GetDocument() != &document) {
    return "The result must be in the same document";
  }
  if (element.TagQName().namespace_uri != html_names::kXhtmlNamespace) {
    return "The result must have HTML namespace";
  }
  if (element.LocalName() != tag_name.local_name) {
    return "The result must have the same localName";
  }
  return {};
}

// Reports what `try_catch` caught in the current context, as Blink's
// V8ScriptRunner::ReportException() does: from the exception alone, so that
// nothing of a thrown object's own runs, as a verbose catch's message would
// run its toString().
void Report(v8::Isolate* isolate, const v8::TryCatch& try_catch) {
  if (try_catch.HasCaught() && try_catch.CanContinue()) {
    bindings::ReportException(isolate, try_catch.Exception());
  }
}

// The incumbent realm of define() while a constructor or a callback runs, as
// Blink's callbacks back it up for what they call, or none if its window has
// no context.
class IncumbentScope final {
 public:
  IncumbentScope(v8::Isolate* isolate, Window* window) {
    v8::Local<v8::Context> context;
    if (window && window->ContextOfGlobalProxy(isolate).ToLocal(&context)) {
      scope_.emplace(context);
    }
  }
  IncumbentScope(const IncumbentScope&) = delete;
  IncumbentScope& operator=(const IncumbentScope&) = delete;
  ~IncumbentScope() = default;

 private:
  std::optional<v8::Context::BackupIncumbentScope> scope_;
};

// Reports an error that the DOM makes, with no call's context in front of
// its message, as Blink's V8ThrowException::CreateTypeError() and
// V8ThrowDOMException::CreateOrEmpty() make the ones it reports: a TypeError,
// or a DOMException of `dom_exception_name`.
void ReportNew(v8::Isolate* isolate,
               std::string_view dom_exception_name,
               std::string_view message) {
  const v8::Local<v8::Value> exception =
      dom_exception_name.empty()
          ? v8::Exception::TypeError(
                bindings::ToV8StringFromUtf8(isolate, message))
          : bindings::PerIsolateData::From(isolate)
                ->dom_exception_hooks()
                .create(isolate, dom_exception_name, message);
  bindings::ReportException(isolate, exception);
}

// Whether `context`, a function's realm, still runs scripts: a window's
// whose context has not gone with its frame, as Blink's
// CallbackFunctionBase checks its relevant ScriptState.
bool IsLiveRealm(v8::Isolate* isolate, v8::Local<v8::Context> context) {
  const Window* const window = Window::From(isolate, context);
  return !window || window->HasContext();
}

// The window of the incumbent realm, or null.
Window* IncumbentWindow(v8::Isolate* isolate) {
  const v8::Local<v8::Context> context = isolate->GetIncumbentContext();
  return context.IsEmpty() ? nullptr : Window::From(isolate, context);
}

// Whether a definition whose formAssociated is true was made, which stays
// true.
bool g_may_have_form_associated_custom_elements = false;

// The construction stack of a window and a constructor, as Blink keeps them
// while any construction runs.
struct ConstructionStackEntry {
  cppgc::Persistent<CustomElementDefinition> definition;
  cppgc::Persistent<Element> element;
};
struct ConstructionStack {
  cppgc::Persistent<const Window> window;
  v8::Global<v8::Object> constructor;
  std::vector<ConstructionStackEntry> entries;
};
std::vector<std::unique_ptr<ConstructionStack>>& ConstructionStacks() {
  static base::NoDestructor<std::vector<std::unique_ptr<ConstructionStack>>>
      stacks;
  return *stacks;
}
size_t g_construction_nesting = 0;

ConstructionStack* FindConstructionStack(const Window* window,
                                         v8::Local<v8::Object> constructor) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  for (const std::unique_ptr<ConstructionStack>& stack : ConstructionStacks()) {
    if (stack->window.Get() == window &&
        stack->constructor.Get(isolate) == constructor) {
      return stack.get();
    }
  }
  return nullptr;
}

// Blink's CustomElementConstructionStackScope.
class ConstructionStackScope final {
 public:
  ConstructionStackScope(CustomElementDefinition& definition,
                         Element& element) {
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const Window* const window = definition.GetRegistry().GetOwnerWindow();
    const v8::Local<v8::Object> constructor = definition.Constructor(isolate);
    ConstructionStack* stack = FindConstructionStack(window, constructor);
    if (!stack) {
      auto made = std::make_unique<ConstructionStack>();
      made->window = window;
      made->constructor.Reset(isolate, constructor);
      stack = made.get();
      ConstructionStacks().push_back(std::move(made));
    }
    stack->entries.push_back({&definition, &element});
    stack_ = stack;
    ++g_construction_nesting;
  }
  ConstructionStackScope(const ConstructionStackScope&) = delete;
  ConstructionStackScope& operator=(const ConstructionStackScope&) = delete;
  ~ConstructionStackScope() {
    stack_->entries.pop_back();
    if (--g_construction_nesting == 0) {
      ConstructionStacks().clear();
    }
  }

 private:
  raw_ptr<ConstructionStack> stack_ = nullptr;
};

}  // namespace

CustomElementDefinitionProperties::CustomElementDefinitionProperties() =
    default;
CustomElementDefinitionProperties::~CustomElementDefinitionProperties() =
    default;

bool ReadDefinitionProperties(v8::Isolate* isolate,
                              v8::Local<v8::Function> constructor,
                              CustomElementDefinitionProperties& properties,
                              bindings::ExceptionState& exception_state) {
  // The prototype, which must be an object, then its callbacks.
  v8::Local<v8::Value> prototype_value;
  if (!GetStaticProperty(isolate, constructor, "prototype", &prototype_value,
                         exception_state)) {
    return false;
  }
  if (!prototype_value->IsObject()) {
    exception_state.ThrowTypeError("constructor prototype is not an object");
    return false;
  }
  const v8::Local<v8::Object> prototype = prototype_value.As<v8::Object>();
  if (!GetMethodOrUndefined(isolate, prototype, "connectedCallback",
                            &properties.connected_callback, exception_state) ||
      !GetMethodOrUndefined(isolate, prototype, "disconnectedCallback",
                            &properties.disconnected_callback,
                            exception_state) ||
      !GetMethodOrUndefined(isolate, prototype, "connectedMoveCallback",
                            &properties.connected_move_callback,
                            exception_state) ||
      !GetMethodOrUndefined(isolate, prototype, "adoptedCallback",
                            &properties.adopted_callback, exception_state) ||
      !GetMethodOrUndefined(isolate, prototype, "attributeChangedCallback",
                            &properties.attribute_changed_callback,
                            exception_state)) {
    return false;
  }
  // observedAttributes, read only with an attributeChangedCallback.
  if (!properties.attribute_changed_callback.IsEmpty()) {
    v8::Local<v8::Value> observed;
    if (!GetStaticProperty(isolate, constructor, "observedAttributes",
                           &observed, exception_state)) {
      return false;
    }
    if (!observed->IsUndefined()) {
      std::vector<std::u16string> names;
      if (!ToStringSequence(isolate, observed, &names, exception_state)) {
        return false;
      }
      properties.observed_attributes.insert(names.begin(), names.end());
    }
  }
  v8::Local<v8::Value> disabled;
  if (!GetStaticProperty(isolate, constructor, "disabledFeatures", &disabled,
                         exception_state)) {
    return false;
  }
  if (!disabled->IsUndefined() &&
      !ToStringSequence(isolate, disabled, &properties.disabled_features,
                        exception_state)) {
    return false;
  }
  v8::Local<v8::Value> form_associated;
  if (!GetStaticProperty(isolate, constructor, "formAssociated",
                         &form_associated, exception_state)) {
    return false;
  }
  if (!form_associated->IsUndefined()) {
    properties.form_associated = form_associated->BooleanValue(isolate);
  }
  // A form-associated element's callbacks, toolFillCallback among them,
  // which Blink reads whatever its feature.
  if (properties.form_associated &&
      (!GetMethodOrUndefined(isolate, prototype, "formAssociatedCallback",
                             &properties.form_associated_callback,
                             exception_state) ||
       !GetMethodOrUndefined(isolate, prototype, "formResetCallback",
                             &properties.form_reset_callback,
                             exception_state) ||
       !GetMethodOrUndefined(isolate, prototype, "formDisabledCallback",
                             &properties.form_disabled_callback,
                             exception_state) ||
       !GetMethodOrUndefined(isolate, prototype, "formStateRestoreCallback",
                             &properties.form_state_restore_callback,
                             exception_state) ||
       !GetMethodOrUndefined(isolate, prototype, "toolFillCallback",
                             &properties.tool_fill_callback,
                             exception_state))) {
    return false;
  }
  return true;
}

CustomElementDefinition::CustomElementDefinition(
    v8::Isolate* isolate,
    CustomElementRegistry& registry,
    const std::u16string& name,
    const std::u16string& local_name,
    v8::Local<v8::Function> constructor,
    const CustomElementDefinitionProperties& properties)
    : registry_(&registry),
      define_window_(
          Window::From(isolate,
                       bindings::ReceiverRealmScope::CreationContext(isolate))),
      incumbent_window_(IncumbentWindow(isolate)),
      name_(name),
      local_name_(local_name),
      observed_attributes_(properties.observed_attributes),
      disable_shadow_(
          std::ranges::find(properties.disabled_features, u"shadow") !=
          properties.disabled_features.end()),
      disable_internals_(
          std::ranges::find(properties.disabled_features, u"internals") !=
          properties.disabled_features.end()),
      form_associated_(properties.form_associated) {
  if (form_associated_) {
    g_may_have_form_associated_custom_elements = true;
  }
  constructor_.Reset(isolate, constructor);
  const auto keep = [isolate](v8::TracedReference<v8::Function>& slot,
                              v8::Local<v8::Function> function) {
    if (!function.IsEmpty()) {
      slot.Reset(isolate, function);
    }
  };
  keep(connected_callback_, properties.connected_callback);
  keep(disconnected_callback_, properties.disconnected_callback);
  keep(connected_move_callback_, properties.connected_move_callback);
  keep(adopted_callback_, properties.adopted_callback);
  keep(attribute_changed_callback_, properties.attribute_changed_callback);
  keep(form_associated_callback_, properties.form_associated_callback);
  keep(form_reset_callback_, properties.form_reset_callback);
  keep(form_disabled_callback_, properties.form_disabled_callback);
  keep(form_state_restore_callback_, properties.form_state_restore_callback);
  keep(tool_fill_callback_, properties.tool_fill_callback);
}

CustomElementDefinition::~CustomElementDefinition() = default;

void CustomElementDefinition::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(registry_);
  visitor->Trace(define_window_);
  visitor->Trace(incumbent_window_);
  visitor->Trace(constructor_);
  visitor->Trace(connected_callback_);
  visitor->Trace(disconnected_callback_);
  visitor->Trace(connected_move_callback_);
  visitor->Trace(adopted_callback_);
  visitor->Trace(attribute_changed_callback_);
  visitor->Trace(form_associated_callback_);
  visitor->Trace(form_reset_callback_);
  visitor->Trace(form_disabled_callback_);
  visitor->Trace(form_state_restore_callback_);
  visitor->Trace(tool_fill_callback_);
}

v8::Local<v8::Function> CustomElementDefinition::Constructor(
    v8::Isolate* isolate) const {
  return constructor_.Get(isolate);
}

bool CustomElementDefinition::HasConnectedCallback() const {
  return !connected_callback_.IsEmpty();
}

bool CustomElementDefinition::HasDisconnectedCallback() const {
  return !disconnected_callback_.IsEmpty();
}

bool CustomElementDefinition::HasConnectedMoveCallback() const {
  return !connected_move_callback_.IsEmpty();
}

bool CustomElementDefinition::HasAdoptedCallback() const {
  return !adopted_callback_.IsEmpty();
}

bool CustomElementDefinition::HasAttributeChangedCallback(
    const QualifiedName& name) const {
  // Blink matches the local name alone, of any namespace.
  return observed_attributes_.contains(name.local_name);
}

bool CustomElementDefinition::HasFormAssociatedCallback() const {
  return !form_associated_callback_.IsEmpty();
}

bool CustomElementDefinition::HasFormDisabledCallback() const {
  return !form_disabled_callback_.IsEmpty();
}

bool CustomElementDefinition::HasFormResetCallback() const {
  return !form_reset_callback_.IsEmpty();
}

HTMLElement* CustomElementDefinition::CreateElementForConstructor(
    Document& document) {
  HTMLElement* element = nullptr;
  if (IsAutonomous()) {
    element = HTMLElement::Create(document, local_name_);
  } else {
    element = CreateHTMLElement(document, local_name_);
    element->SetIsValue(name_);
  }
  element->SetCustomElementState(CustomElementState::kUndefined);
  element->SetCustomElementDefinition(this);
  return element;
}

Element* CustomElementDefinition::CreateElement(Document& document,
                                                const QualifiedName& tag_name,
                                                bool asynchronous) {
  if (!IsAutonomous()) {
    // A customized built-in element, which runs its constructor as an
    // upgrade.
    HTMLElement* const element = CreateHTMLElement(document, local_name_);
    if (tag_name.prefix) {
      element->SetPrefixForCreateElementNS(tag_name.prefix);
    }
    element->SetCustomElementState(CustomElementState::kUndefined);
    element->SetIsValue(name_);
    if (asynchronous) {
      EnqueueUpgradeReaction(*element);
    } else {
      Upgrade(*element);
    }
    return element;
  }
  // The autonomous element keeps the registry, as Blink's
  // CustomElementDefinition::CreateElement() gives it.
  if (asynchronous) {
    HTMLElement* const element = HTMLElement::Create(document, local_name_);
    if (tag_name.prefix) {
      element->SetPrefixForCreateElementNS(tag_name.prefix);
    }
    element->SetCustomElementState(CustomElementState::kUndefined);
    element->SetCustomElementRegistry(RegistryAssignment::kExplicit,
                                      registry_.Get());
    EnqueueUpgradeReaction(*element);
    return element;
  }
  // A scoped registry's element is made first, keeping the registry, which
  // the constructor may read, and HTMLElement() takes it from the
  // construction stack, as the window's registry does not find this
  // definition.
  std::optional<ConstructionStackScope> scoped_construction;
  if (!registry_->IsGlobalRegistry()) {
    HTMLElement* const element = CreateElementForConstructor(document);
    element->SetCustomElementRegistry(RegistryAssignment::kExplicit,
                                      registry_.Get());
    scoped_construction.emplace(*this, *element);
  }
  // Blink's CreateAutonomousCustomElementSync(): the constructor makes it,
  // and what goes wrong gives a failed element instead, reported.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const auto failed = [&]() -> Element* {
    // Blink's CreateFailedElement(), with the name that was asked for, and
    // the registry.
    HTMLUnknownElement* const element =
        HTMLUnknownElement::Create(document, local_name_);
    if (tag_name.prefix) {
      element->SetPrefixForCreateElementNS(tag_name.prefix);
    }
    element->SetCustomElementState(CustomElementState::kFailed);
    element->SetCustomElementRegistry(RegistryAssignment::kExplicit,
                                      registry_.Get());
    return element;
  };
  v8::Local<v8::Context> context;
  if (!DefinitionContext(isolate).ToLocal(&context)) {
    return failed();
  }
  const v8::Context::Scope context_scope(context);
  const v8::TryCatch try_catch(isolate);
  if (!IsRunnable(isolate, constructor_.Get(isolate))) {
    // Blink's callback for the constructor throws this, which the call's
    // context goes in front of.
    isolate->ThrowException(v8::Exception::Error(bindings::ToV8StringFromUtf8(
        isolate, "The provided callback is no longer runnable.")));
    Report(isolate, try_catch);
    return failed();
  }
  Element* const element = CallConstructor(isolate);
  if (try_catch.HasCaught()) {
    Report(isolate, try_catch);
    return failed();
  }
  std::string_view problem;
  bool type_error = false;
  if (!element || !element->IsHTMLElement()) {
    problem = "The result must implement HTMLElement interface";
    type_error = true;
  } else {
    problem = ErrorForConstructorResult(*element, document, tag_name);
  }
  if (!problem.empty()) {
    // Blink's CheckConstructorResult() throws through the call's exception
    // state, which puts its context in front of a TypeError's message.
    if (type_error) {
      {
        bindings::ExceptionState exception_state(isolate);
        exception_state.ThrowTypeError(problem);
      }
      Report(isolate, try_catch);
    } else {
      ReportNew(isolate, "NotSupportedError", problem);
    }
    return failed();
  }
  if (element->TagQName().prefix != tag_name.prefix) {
    element->SetPrefixForCreateElementNS(tag_name.prefix);
  }
  return element;
}

void CustomElementDefinition::Upgrade(Element& element) {
  if (element.GetCustomElementState() != CustomElementState::kUndefined &&
      element.GetCustomElementState() != CustomElementState::kUncustomized) {
    return;
  }
  element.SetCustomElementState(CustomElementState::kFailed);
  // The callbacks that the upgrade queues before the constructor runs: each
  // observed attribute's, then connectedCallback if it is connected.
  if (!observed_attributes_.empty()) {
    for (const std::u16string& name : observed_attributes_) {
      element.SynchronizeAttribute(name);
    }
    const std::vector<Element::Attribute> attributes =
        element.AttributesWithoutUpdate();
    for (const Element::Attribute& attribute : attributes) {
      if (HasAttributeChangedCallback(attribute.name)) {
        EnqueueAttributeChangedCallback(element, attribute.name, std::nullopt,
                                        attribute.value);
      }
    }
  }
  if (element.IsConnected() && HasConnectedCallback()) {
    EnqueueConnectedCallback(element);
  }
  bool succeeded = false;
  {
    const ConstructionStackScope construction(*this, element);
    succeeded = RunConstructor(element);
  }
  if (!succeeded) {
    custom_element_reactions::ClearQueue(element);
    return;
  }
  element.SetCustomElementDefinition(this);
  // The definition may make it a form-associated custom element, whose
  // ElementInternals hears of attributes that it had: its disabled
  // attribute, and, through DidUpgrade(), the tree that it is in.
  if (ListedElement* const listed = ListedElement::From(element);
      listed && element.FindAttribute(u"disabled")) {
    listed->DisabledAttributeChanged();
  }
  if (IsFormAssociated()) {
    static_cast<HTMLElement&>(element).EnsureElementInternals().DidUpgrade();
  }
}

bool CustomElementDefinition::RunConstructor(Element& element) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Context> context;
  if (!DefinitionContext(isolate).ToLocal(&context)) {
    return false;
  }
  // What goes wrong is reported in the definition's realm, but for what the
  // constructor throws, which goes to the constructor's.
  const v8::Context::Scope context_scope(context);
  const v8::TryCatch try_catch(isolate);
  if (DisableShadow() && element.GetShadowRoot()) {
    ReportNew(isolate, "NotSupportedError",
              "The element already has a ShadowRoot though it is disabled by "
              "disabledFeatures static field.");
    return false;
  }
  element.SetCustomElementState(CustomElementState::kPreCustomized);
  // A constructor that may no longer run fails the upgrade with nothing
  // reported, as Blink's callback throws into the verbose catch here.
  if (!IsRunnable(isolate, constructor_.Get(isolate))) {
    return false;
  }
  Element* const result = CallConstructor(isolate);
  if (try_catch.HasCaught()) {
    // In the constructor's realm, whose window's error event fires.
    if (try_catch.CanContinue()) {
      bindings::ReportExceptionInCallbackRealm(
          isolate, constructor_.Get(isolate), try_catch);
    }
    return false;
  }
  if (result != &element) {
    ReportNew(isolate, "",
              "custom element constructors must call super() first and must "
              "not return a different object");
    return false;
  }
  return true;
}

v8::MaybeLocal<v8::Context> CustomElementDefinition::DefinitionContext(
    v8::Isolate* isolate) const {
  if (!define_window_ || !define_window_->HasContext()) {
    return v8::MaybeLocal<v8::Context>();
  }
  return define_window_->ContextOfGlobalProxy(isolate);
}

bool CustomElementDefinition::IsRunnable(
    v8::Isolate* isolate,
    v8::Local<v8::Function> function) const {
  v8::Local<v8::Context> context;
  return function->GetCreationContext(isolate).ToLocal(&context) &&
         IsLiveRealm(isolate, context) &&
         (!incumbent_window_ || (incumbent_window_->HasContext() &&
                                 incumbent_window_->CanExecuteScripts(
                                     /*about_to_execute=*/true)));
}

const bindings::WrapperTypeInfo&
CustomElementDefinition::BuiltInWrapperTypeInfo(Document& document) {
  if (!built_in_wrapper_type_info_) {
    built_in_wrapper_type_info_ =
        CreateHTMLElement(document, local_name_)->GetWrapperTypeInfo();
  }
  return *built_in_wrapper_type_info_;
}

Element* CustomElementDefinition::CallConstructor(v8::Isolate* isolate) {
  const v8::Local<v8::Function> constructor = constructor_.Get(isolate);
  v8::Local<v8::Context> context;
  if (!IsRunnable(isolate, constructor) ||
      !constructor->GetCreationContext(isolate).ToLocal(&context)) {
    return nullptr;
  }
  const v8::Context::Scope context_scope(context);
  const IncumbentScope incumbent(isolate, incumbent_window_.Get());
  // The microtasks that the constructor queues run once it returns, if no
  // script is running, as Blink's V8ScriptRunner::CallAsConstructor() runs
  // them.
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  v8::Local<v8::Object> result;
  if (!constructor->NewInstance(context, 0, nullptr).ToLocal(&result)) {
    return nullptr;
  }
  return bindings::ToWrappableOf<Element>(
      isolate, bindings::V8Element::kWrapperTypeInfo, result);
}

void CustomElementDefinition::EnqueueUpgradeReaction(Element& element) {
  custom_element_reactions::Enqueue(
      element, *CustomElementReaction::CreateUpgrade(*this));
}

void CustomElementDefinition::EnqueueConnectedCallback(Element& element) {
  custom_element_reactions::Enqueue(
      element, *CustomElementReaction::CreateCallback(
                   CustomElementReaction::Kind::kConnected, *this));
}

void CustomElementDefinition::EnqueueDisconnectedCallback(Element& element) {
  custom_element_reactions::Enqueue(
      element, *CustomElementReaction::CreateCallback(
                   CustomElementReaction::Kind::kDisconnected, *this));
}

void CustomElementDefinition::EnqueueConnectedMoveCallback(Element& element) {
  custom_element_reactions::Enqueue(
      element, *CustomElementReaction::CreateCallback(
                   CustomElementReaction::Kind::kConnectedMove, *this));
}

void CustomElementDefinition::EnqueueAdoptedCallback(Element& element,
                                                     Document& old_document,
                                                     Document& new_document) {
  custom_element_reactions::Enqueue(
      element,
      *CustomElementReaction::CreateAdopted(*this, old_document, new_document));
}

void CustomElementDefinition::EnqueueAttributeChangedCallback(
    Element& element,
    const QualifiedName& name,
    const std::optional<std::u16string>& old_value,
    const std::optional<std::u16string>& new_value) {
  custom_element_reactions::Enqueue(
      element, *CustomElementReaction::CreateAttributeChanged(
                   *this, name, old_value, new_value));
}

void CustomElementDefinition::EnqueueFormAssociatedCallback(
    Element& element,
    HTMLFormElement* nullable_form) {
  custom_element_reactions::Enqueue(
      element,
      *CustomElementReaction::CreateFormAssociated(*this, nullable_form));
}

void CustomElementDefinition::EnqueueFormDisabledCallback(Element& element,
                                                          bool is_disabled) {
  custom_element_reactions::Enqueue(
      element, *CustomElementReaction::CreateFormDisabled(*this, is_disabled));
}

void CustomElementDefinition::EnqueueFormResetCallback(Element& element) {
  custom_element_reactions::Enqueue(
      element, *CustomElementReaction::CreateCallback(
                   CustomElementReaction::Kind::kFormReset, *this));
}

void CustomElementDefinition::RunCallback(
    const v8::TracedReference<v8::Function>& callback,
    Element& element,
    std::vector<v8::Local<v8::Value>> arguments) {
  RunCallbackMakingArguments(callback, element, [&arguments](v8::Isolate*) {
    return std::move(arguments);
  });
}

void CustomElementDefinition::RunCallbackMakingArguments(
    const v8::TracedReference<v8::Function>& callback,
    Element& element,
    base::FunctionRef<std::vector<v8::Local<v8::Value>>(v8::Isolate*)>
        make_arguments) {
  if (callback.IsEmpty()) {
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  const v8::Local<v8::Function> function = callback.Get(isolate);
  v8::Local<v8::Context> context;
  if (!IsRunnable(isolate, function) ||
      !function->GetCreationContext(isolate).ToLocal(&context)) {
    return;
  }
  const v8::Context::Scope context_scope(context);
  const IncumbentScope incumbent(isolate, incumbent_window_.Get());
  const v8::TryCatch try_catch(isolate);
  // The HTML Standard's clean up after running a callback: its microtasks run
  // once it returns, if no script is running, as Blink's
  // V8ScriptRunner::CallFunction() runs them.
  const v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kRunMicrotasks);
  std::vector<v8::Local<v8::Value>> arguments;
  {
    const bindings::ReceiverRealmScope callback_realm(isolate);
    arguments = make_arguments(isolate);
  }
  if (function
          ->Call(context, element.ToV8(isolate),
                 static_cast<int>(arguments.size()), arguments.data())
          .IsEmpty() &&
      try_catch.HasCaught() && try_catch.CanContinue()) {
    bindings::ReportExceptionInCallbackRealm(isolate, function, try_catch);
  }
}

void CustomElementDefinition::RunConnectedCallback(Element& element) {
  RunCallback(connected_callback_, element, {});
}

void CustomElementDefinition::RunDisconnectedCallback(Element& element) {
  RunCallback(disconnected_callback_, element, {});
}

void CustomElementDefinition::RunConnectedMoveCallback(Element& element) {
  RunCallback(connected_move_callback_, element, {});
}

void CustomElementDefinition::RunAdoptedCallback(Element& element,
                                                 Document& old_document,
                                                 Document& new_document) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  RunCallback(adopted_callback_, element,
              {old_document.ToV8(isolate), new_document.ToV8(isolate)});
}

void CustomElementDefinition::RunAttributeChangedCallback(
    Element& element,
    const QualifiedName& name,
    const std::optional<std::u16string>& old_value,
    const std::optional<std::u16string>& new_value) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  RunCallback(attribute_changed_callback_, element,
              {bindings::ToV8String(isolate, name.local_name),
               bindings::ToV8NullableString(isolate, old_value),
               bindings::ToV8NullableString(isolate, new_value),
               bindings::ToV8NullableString(isolate, name.namespace_uri)});
}

void CustomElementDefinition::RunFormAssociatedCallback(
    Element& element,
    HTMLFormElement* nullable_form) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  RunCallbackMakingArguments(form_associated_callback_, element,
                             [nullable_form](v8::Isolate* isolate) {
                               return std::vector<v8::Local<v8::Value>>{
                                   nullable_form
                                       ? nullable_form->ToV8(isolate)
                                       : v8::Null(isolate).As<v8::Value>()};
                             });
}

void CustomElementDefinition::RunFormResetCallback(Element& element) {
  RunCallback(form_reset_callback_, element, {});
}

void CustomElementDefinition::RunFormDisabledCallback(Element& element,
                                                      bool is_disabled) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::HandleScope handle_scope(isolate);
  RunCallback(form_disabled_callback_, element,
              {v8::Boolean::New(isolate, is_disabled)});
}

bool MayHaveFormAssociatedCustomElements() {
  return g_may_have_form_associated_custom_elements;
}

CustomElementConstructionEntry TopOfConstructionStack(
    const Window* window,
    v8::Local<v8::Object> constructor) {
  ConstructionStack* const stack = FindConstructionStack(window, constructor);
  if (!stack || stack->entries.empty()) {
    return {};
  }
  return {stack->entries.back().definition, stack->entries.back().element,
          true};
}

void TakeTopOfConstructionStack(const Window* window,
                                v8::Local<v8::Object> constructor) {
  ConstructionStack* const stack = FindConstructionStack(window, constructor);
  if (stack && !stack->entries.empty()) {
    stack->entries.back().element = nullptr;
  }
}

}  // namespace mitto
