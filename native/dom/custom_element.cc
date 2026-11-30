// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_element.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_html_constructor.cc

#include "mitto/dom/custom_element.h"

#include <string_view>

#include "mitto/bindings/exception_messages.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/idl_member_installer.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_html_element.h"
#include "mitto/bindings/wrapper_type_info.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/custom_element_registry.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-template.h"

namespace mitto::custom_element {

namespace {

// Throws an Error, as Blink's V8ThrowException::ThrowError() does.
void ThrowPlainError(v8::Isolate* isolate, std::string_view message) {
  isolate->ThrowException(
      v8::Exception::Error(bindings::ToV8StringFromUtf8(isolate, message)));
}

}  // namespace

CustomElementRegistry* RegistryOf(const Element& element) {
  if (ShadowRoot* const shadow_root = element.ContainingShadowRoot()) {
    return shadow_root->CustomElementRegistry();
  }
  return element.GetDocument().CustomElementRegistry();
}

Element* CreateElement(Document& document,
                       const QualifiedName& name,
                       const std::optional<std::u16string>& is,
                       bool asynchronous) {
  const bool html = name.namespace_uri == html_names::kXhtmlNamespace;
  if (html) {
    // DefinitionFor() looks up an autonomous definition of the local name
    // first, whose element keeps no is value, then a customized built-in one
    // of the is value, as the DOM Standard's lookup does.
    if (CustomElementRegistry* const registry =
            document.CustomElementRegistry()) {
      if (CustomElementDefinition* const definition = registry->DefinitionFor(
              is ? *is : name.local_name, name.local_name)) {
        return definition->CreateElement(document, name, asynchronous);
      }
    }
  }
  // Blink's CreateUncustomizedOrUndefinedElement().
  const bool custom_name = IsValidCustomElementName(name.local_name);
  Element* const element = custom_name
                               ? HTMLElement::Create(document, name.local_name)
                               : CreateHTMLElement(document, name.local_name);
  if (name.prefix) {
    element->SetPrefixForCreateElementNS(name.prefix);
  }
  if (is) {
    element->SetIsValue(*is);
  }
  if (html && (custom_name || is)) {
    element->SetCustomElementState(CustomElementState::kUndefined);
  }
  return element;
}

void TryToUpgrade(Element& element) {
  TryToUpgrade(element, RegistryOf(element));
}

void EnqueueConnectedCallback(Element& element) {
  CustomElementDefinition* const definition =
      element.GetCustomElementDefinition();
  if (definition && definition->HasConnectedCallback()) {
    definition->EnqueueConnectedCallback(element);
  }
}

void EnqueueConnectedMoveCallback(Element& element) {
  CustomElementDefinition* const definition =
      element.GetCustomElementDefinition();
  if (!definition) {
    return;
  }
  if (definition->HasConnectedMoveCallback()) {
    definition->EnqueueConnectedMoveCallback(element);
    return;
  }
  EnqueueDisconnectedCallback(element);
  EnqueueConnectedCallback(element);
}

void EnqueueDisconnectedCallback(Element& element) {
  CustomElementDefinition* const definition =
      element.GetCustomElementDefinition();
  if (definition && definition->HasDisconnectedCallback()) {
    definition->EnqueueDisconnectedCallback(element);
  }
}

void EnqueueAdoptedCallback(Element& element,
                            Document& old_document,
                            Document& new_document) {
  CustomElementDefinition* const definition =
      element.GetCustomElementDefinition();
  if (definition && definition->HasAdoptedCallback()) {
    definition->EnqueueAdoptedCallback(element, old_document, new_document);
  }
}

void EnqueueAttributeChangedCallback(
    Element& element,
    const QualifiedName& name,
    const std::optional<std::u16string>& old_value,
    const std::optional<std::u16string>& new_value) {
  CustomElementDefinition* const definition =
      element.GetCustomElementDefinition();
  if (definition && definition->HasAttributeChangedCallback(name)) {
    definition->EnqueueAttributeChangedCallback(element, name, old_value,
                                                new_value);
  }
}

CustomElementRegistry* RegistryOfTree(const Node& node) {
  if (ShadowRoot* const shadow_root = node.ContainingShadowRoot()) {
    return shadow_root->CustomElementRegistry();
  }
  return node.GetDocument().CustomElementRegistry();
}

void TryToUpgrade(Element& element, CustomElementRegistry* registry) {
  if (!registry) {
    return;
  }
  const std::optional<std::u16string>& is = element.IsValue();
  if (CustomElementDefinition* const definition = registry->DefinitionFor(
          is ? *is : element.LocalName(), element.LocalName())) {
    definition->EnqueueUpgradeReaction(element);
  } else {
    registry->AddCandidate(element);
  }
}

void HTMLConstructor(const v8::FunctionCallbackInfo<v8::Value>& info,
                     const bindings::WrapperTypeInfo& wrapper_type_info) {
  v8::Isolate* const isolate = info.GetIsolate();
  if (!info.IsConstructCall()) {
    bindings::ThrowTypeError(
        isolate, bindings::ExceptionMessages::ConstructorCalledAsFunction());
    return;
  }
  const v8::Local<v8::Context> context = isolate->GetCurrentContext();
  Window* const window = Window::From(isolate, context);
  if (!window || !window->HasContext()) {
    ThrowPlainError(isolate, "The context has been destroyed");
    return;
  }
  // new.target must not be the interface's own function, and must be a
  // definition's constructor: the one whose construction runs, or the
  // window's registry's.
  const v8::Local<v8::Value> new_target = info.NewTarget();
  const v8::Local<v8::Function> active_function =
      bindings::InterfaceObject(context, wrapper_type_info);
  if (new_target == active_function || !new_target->IsObject()) {
    bindings::ThrowTypeError(isolate, "Illegal constructor");
    return;
  }
  const v8::Local<v8::Object> constructor = new_target.As<v8::Object>();
  const CustomElementConstructionEntry entry =
      TopOfConstructionStack(window, constructor);
  CustomElementDefinition* definition = entry.definition.Get();
  if (!definition) {
    definition =
        window->CustomElements()->DefinitionForConstructor(constructor);
  }
  if (!definition) {
    bindings::ThrowTypeError(isolate, "Illegal constructor");
    return;
  }
  const cppgc::Persistent<CustomElementDefinition> held(definition);
  if (definition->IsAutonomous()) {
    if (&wrapper_type_info != &bindings::V8HTMLElement::kWrapperTypeInfo) {
      bindings::ThrowTypeError(isolate,
                               "Illegal constructor: autonomous custom "
                               "elements must extend HTMLElement");
      return;
    }
  } else if (&definition->BuiltInWrapperTypeInfo(window->GetDocument()) !=
             &wrapper_type_info) {
    bindings::ThrowTypeError(isolate,
                             "Illegal constructor: localName does not match "
                             "the HTML element interface");
    return;
  }
  // new.target's prototype, or the interface's in new.target's realm.
  v8::Local<v8::Value> prototype;
  if (!constructor
           ->Get(context, bindings::ToV8StringFromUtf8(isolate, "prototype"))
           .ToLocal(&prototype)) {
    return;
  }
  if (!prototype->IsObject()) {
    v8::Local<v8::Context> target_context;
    const auto has_gone = [isolate](v8::Local<v8::Context> realm) {
      const Window* const realm_window = Window::From(isolate, realm);
      return realm_window && !realm_window->HasContext();
    };
    if (!constructor->GetCreationContext(isolate).ToLocal(&target_context) ||
        has_gone(target_context) ||
        !bindings::InterfaceObject(target_context, wrapper_type_info)
             ->Get(target_context,
                   bindings::ToV8StringFromUtf8(isolate, "prototype"))
             .ToLocal(&prototype) ||
        !prototype->IsObject()) {
      ThrowPlainError(isolate, "The context has been destroyed");
      return;
    }
  }
  // The element that an upgrade or createElement() waits for, once, or a
  // new one, as the stack stands now: the prototype's getter may have taken
  // it.
  const CustomElementConstructionEntry current =
      TopOfConstructionStack(window, constructor);
  Element* element = nullptr;
  if (!current.exists) {
    element = definition->CreateElementForConstructor(window->GetDocument());
  } else if (current.element) {
    element = current.element.Get();
    TakeTopOfConstructionStack(window, constructor);
  } else {
    bindings::ThrowTypeError(isolate, "This instance is already constructed");
    return;
  }
  const cppgc::Persistent<Element> held_element(element);
  // Blink's AssociateObjectWithWrapper(): an element that has its wrapper
  // already, as an upgraded one may, keeps it, which super() then gives.
  v8::Local<v8::Object> wrapper;
  if (element->HasWrapper()) {
    wrapper = element->ToV8(isolate);
  } else {
    wrapper = info.This();
    element->AssociateWithWrapper(isolate, wrapper);
  }
  info.GetReturnValue().Set(wrapper);
  bool success = false;
  if (!wrapper->SetPrototype(context, prototype).To(&success)) {
    return;
  }
  if (!success) {
    bindings::ThrowTypeError(isolate,
                             "Unable to call SetPrototype on this element");
  }
}

}  // namespace mitto::custom_element
