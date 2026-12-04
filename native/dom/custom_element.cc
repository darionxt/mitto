// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_element.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_html_constructor.cc

#include "mitto/dom/custom_element.h"

#include <string_view>
#include <utility>
#include <vector>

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
  return element.CustomElementRegistry();
}

Element* CreateElement(Document& document,
                       const QualifiedName& name,
                       const std::optional<std::u16string>& is,
                       bool asynchronous,
                       CustomElementRegistry* registry) {
  const bool html = name.namespace_uri == html_names::kXhtmlNamespace;
  if (html && registry) {
    // DefinitionFor() looks up an autonomous definition of the local name
    // first, whose element keeps no is value, then a customized built-in one
    // of the is value, as the DOM Standard's lookup does.
    if (CustomElementDefinition* const definition = registry->DefinitionFor(
            is ? *is : name.local_name, name.local_name)) {
      return definition->CreateElement(document, name, asynchronous);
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
  SetRegistryOfCreatedElement(*element, registry);
  return element;
}

void SetRegistryOfCreatedElement(Element& element,
                                 CustomElementRegistry* registry) {
  element.SetCustomElementRegistry(
      ShadowRoot::Resolve(registry, RegistryAssignment::kWait), registry);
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

void EnqueueFormAssociatedCallback(Element& element,
                                   HTMLFormElement* nullable_form) {
  CustomElementDefinition* const definition =
      element.GetCustomElementDefinition();
  if (definition && definition->HasFormAssociatedCallback()) {
    definition->EnqueueFormAssociatedCallback(element, nullable_form);
  }
}

void EnqueueFormResetCallback(Element& element) {
  CustomElementDefinition* const definition =
      element.GetCustomElementDefinition();
  if (definition && definition->HasFormResetCallback()) {
    definition->EnqueueFormResetCallback(element);
  }
}

void EnqueueFormDisabledCallback(Element& element, bool is_disabled) {
  CustomElementDefinition* const definition =
      element.GetCustomElementDefinition();
  if (definition && definition->HasFormDisabledCallback()) {
    definition->EnqueueFormDisabledCallback(element, is_disabled);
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
    // The element's document joins the registry's, whose candidates in it a
    // definition then finds.
    registry->AssociatedWith(element.GetDocument());
    registry->AddCandidate(element);
  }
}

TreeScopeMove::TreeScopeMove(Node& root,
                             Document& new_document,
                             const Node* new_tree)
    : root_(&root),
      old_document_(&root.GetDocument()),
      new_document_(&new_document) {
  if (!old_document_->ScopedCustomElementRegistryUsed() &&
      !new_document.ScopedCustomElementRegistryUsed()) {
    return;
  }
  // The trees of a document are the same unless one is a shadow tree:
  // `root`'s, whose parent is the old tree's node, and the new one.
  const Node* const parent = root.ParentNode();
  const bool from_shadow_tree = parent && parent->IsInShadowTree();
  const bool to_shadow_tree = new_tree && new_tree->IsInShadowTree();
  if (old_document_ == new_document_ && !from_shadow_tree && !to_shadow_tree) {
    return;
  }
  handle_ = true;
  // The registry of the tree that `root` leaves, which its elements have
  // unless they keep their own, found once rather than from each of them.
  const auto registry_in = [](const Element& element,
                              CustomElementRegistry* tree_registry) {
    return element.KeepsCustomElementRegistry() &&
                   element.GetDocument().ScopedCustomElementRegistryUsed()
               ? element.CustomElementRegistry()
               : tree_registry;
  };
  CustomElementRegistry* const old_tree_registry =
      RegistryOfTree(parent ? *parent : root);
  // Blink's WillMoveTreeToNewDocument(): before a move to another document,
  // each element whose registry is the old document's keeps it, shadow trees
  // too, whose elements the move then leaves as they are.
  if (old_document_ != new_document_ &&
      old_document_->ScopedCustomElementRegistryUsed()) {
    CustomElementRegistry* const old_registry =
        old_document_->CustomElementRegistry();
    std::vector<std::pair<cppgc::Persistent<Node>,
                          cppgc::Persistent<CustomElementRegistry>>>
        trees = {{&root, old_tree_registry}};
    while (!trees.empty()) {
      const cppgc::Persistent<Node> tree_root = trees.back().first;
      CustomElementRegistry* const tree_registry = trees.back().second.Get();
      trees.pop_back();
      for (Node* node = tree_root.Get(); node;
           node = node->NextInTree(tree_root.Get())) {
        if (!node->IsElementNode()) {
          continue;
        }
        auto& element = static_cast<Element&>(*node);
        CustomElementRegistry* const registry =
            registry_in(element, tree_registry);
        if (registry && registry == old_registry) {
          element.SetCustomElementRegistry(RegistryAssignment::kExplicit,
                                           registry, /*always_retain=*/true);
        }
        if (ShadowRoot* const shadow_root = element.GetShadowRoot()) {
          trees.emplace_back(shadow_root, shadow_root->CustomElementRegistry());
        }
      }
    }
  }
  new_tree_registry_ = new_tree ? RegistryOfTree(*new_tree)
                                : new_document.CustomElementRegistry();
  // Each element of `root`'s tree, not of the shadow trees that move with
  // it, with its registry before the move.
  for (Node* node = &root; node; node = node->NextInTree(&root)) {
    if (node->IsElementNode()) {
      auto& element = static_cast<Element&>(*node);
      elements_.push_back({&element, registry_in(element, old_tree_registry)});
    }
  }
}

TreeScopeMove::~TreeScopeMove() = default;

void TreeScopeMove::Finish() {
  if (!handle_) {
    return;
  }
  const bool new_document = old_document_ != new_document_;
  if (new_document && old_document_->ScopedCustomElementRegistryUsed()) {
    new_document_->SetScopedCustomElementRegistryUsed();
  }
  for (const Entry& entry : elements_) {
    CustomElementRegistry* const before = entry.registry_before.Get();
    if (new_document) {
      if (!before || before->IsGlobalRegistry()) {
        CustomElementRegistry* const effective_global =
            new_document_->EffectiveGlobalCustomElementRegistry();
        entry.element->SetCustomElementRegistry(
            ShadowRoot::Resolve(effective_global, RegistryAssignment::kWait),
            effective_global, /*always_retain=*/true);
      }
    } else if (!entry.element->KeepsCustomElementRegistry() &&
               before != new_tree_registry_) {
      entry.element->SetCustomElementRegistry(
          ShadowRoot::Resolve(before, RegistryAssignment::kWait), before,
          /*always_retain=*/true);
    }
  }
  if (!new_document) {
    return;
  }
  // Blink's MoveShadowTreeToNewDocument(), for each shadow root that goes
  // with it.
  NodeVector nodes;
  root_->CollectShadowIncludingInclusiveDescendants(nodes);
  for (const cppgc::Persistent<Node>& node : nodes) {
    if (!node->IsShadowRoot()) {
      continue;
    }
    auto& shadow_root = static_cast<ShadowRoot&>(*node);
    CustomElementRegistry* registry = shadow_root.CustomElementRegistry();
    if ((!registry && !shadow_root.ShouldKeepCustomElementRegistryNull()) ||
        (registry && registry->IsGlobalRegistry())) {
      registry = new_document_->EffectiveGlobalCustomElementRegistry();
      shadow_root.SetCustomElementRegistry(
          ShadowRoot::Resolve(registry, RegistryAssignment::kWait), registry);
    }
    if (registry) {
      registry->AssociatedWith(*new_document_);
    }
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
