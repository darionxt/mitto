// Copyright 2016 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A custom element definition of the HTML Standard, as Blink's
// ScriptCustomElementDefinition keeps one: its name and local name, the
// constructor and the lifecycle callbacks that define() read off its
// prototype, its observed attributes, disabled features and whether it is
// form-associated; and what it does with an element: construct it, from
// createElement() or through an upgrade, and run its callbacks.
//
// A constructor that runs for an upgrade or for createElement() finds the
// element that its HTMLElement() call takes on the construction stack, which
// is kept for each window and constructor, as Blink keeps it.
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_definition.cc
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_construction_stack.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/script_custom_element_definition.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/script_custom_element_definition_builder.cc

#ifndef MITTO_DOM_CUSTOM_ELEMENT_DEFINITION_H_
#define MITTO_DOM_CUSTOM_ELEMENT_DEFINITION_H_

#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/functional/function_ref.h"
#include "base/memory/raw_ptr.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
struct WrapperTypeInfo;
}  // namespace bindings

class CustomElementRegistry;
class Document;
class Element;
class HTMLElement;
class HTMLFormElement;
class Window;

// What define() reads off a constructor, in its order, which
// ReadDefinitionProperties() gives: Blink's
// ScriptCustomElementDefinitionBuilder::RememberOriginalProperties().
struct CustomElementDefinitionProperties {
  CustomElementDefinitionProperties();
  CustomElementDefinitionProperties(const CustomElementDefinitionProperties&) =
      delete;
  CustomElementDefinitionProperties& operator=(
      const CustomElementDefinitionProperties&) = delete;
  ~CustomElementDefinitionProperties();

  v8::Local<v8::Function> connected_callback;
  v8::Local<v8::Function> disconnected_callback;
  v8::Local<v8::Function> connected_move_callback;
  v8::Local<v8::Function> adopted_callback;
  v8::Local<v8::Function> attribute_changed_callback;
  v8::Local<v8::Function> form_associated_callback;
  v8::Local<v8::Function> form_reset_callback;
  v8::Local<v8::Function> form_disabled_callback;
  v8::Local<v8::Function> form_state_restore_callback;
  v8::Local<v8::Function> tool_fill_callback;
  std::set<std::u16string> observed_attributes;
  std::vector<std::u16string> disabled_features;
  bool form_associated = false;
};

// Reads them, and returns false if that threw, into `exception_state`.
bool ReadDefinitionProperties(v8::Isolate* isolate,
                              v8::Local<v8::Function> constructor,
                              CustomElementDefinitionProperties& properties,
                              bindings::ExceptionState& exception_state);

class CustomElementDefinition final
    : public cppgc::GarbageCollected<CustomElementDefinition> {
 public:
  CustomElementDefinition(v8::Isolate* isolate,
                          CustomElementRegistry& registry,
                          const std::u16string& name,
                          const std::u16string& local_name,
                          v8::Local<v8::Function> constructor,
                          const CustomElementDefinitionProperties& properties);
  ~CustomElementDefinition();

  void Trace(cppgc::Visitor* visitor) const;

  CustomElementRegistry& GetRegistry() const { return *registry_; }
  // The descriptor: the name, and the local name, which differs for a
  // customized built-in element.
  const std::u16string& GetName() const { return name_; }
  const std::u16string& LocalName() const { return local_name_; }
  bool IsAutonomous() const { return name_ == local_name_; }
  v8::Local<v8::Function> Constructor(v8::Isolate* isolate) const;

  bool HasConnectedCallback() const;
  bool HasDisconnectedCallback() const;
  bool HasConnectedMoveCallback() const;
  bool HasAdoptedCallback() const;
  bool HasAttributeChangedCallback(const QualifiedName& name) const;
  bool HasFormAssociatedCallback() const;
  bool HasFormDisabledCallback() const;
  bool HasFormResetCallback() const;
  bool DisableShadow() const { return disable_shadow_; }
  bool DisableInternals() const { return disable_internals_; }
  bool IsFormAssociated() const { return form_associated_; }

  // The interface of the elements of the local name, for a customized
  // built-in element's HTMLElement() call, as Blink's HtmlElementTypeForTag()
  // gives it.
  const bindings::WrapperTypeInfo& BuiltInWrapperTypeInfo(Document& document);
  // An element for the constructor's HTMLElement() call when no upgrade or
  // createElement() waits for one: undefined, then custom with this
  // definition.
  HTMLElement* CreateElementForConstructor(Document& document);
  // createElement()'s element of this definition, made by running the
  // constructor now, or for an autonomous custom element whose constructor
  // throws or gives no fit element, a failed HTMLUnknownElement, with the
  // error reported; with `asynchronous`, an undefined element that an
  // upgrade reaction waits for.
  Element* CreateElement(Document& document,
                         const QualifiedName& tag_name,
                         bool asynchronous);
  // The DOM Standard's upgrade an element.
  void Upgrade(Element& element);

  void EnqueueUpgradeReaction(Element& element);
  void EnqueueConnectedCallback(Element& element);
  void EnqueueDisconnectedCallback(Element& element);
  void EnqueueConnectedMoveCallback(Element& element);
  void EnqueueAdoptedCallback(Element& element,
                              Document& old_document,
                              Document& new_document);
  void EnqueueAttributeChangedCallback(
      Element& element,
      const QualifiedName& name,
      const std::optional<std::u16string>& old_value,
      const std::optional<std::u16string>& new_value);
  void EnqueueFormAssociatedCallback(Element& element,
                                     HTMLFormElement* nullable_form);
  void EnqueueFormDisabledCallback(Element& element, bool is_disabled);
  void EnqueueFormResetCallback(Element& element);

  void RunConnectedCallback(Element& element);
  void RunDisconnectedCallback(Element& element);
  void RunConnectedMoveCallback(Element& element);
  void RunAdoptedCallback(Element& element,
                          Document& old_document,
                          Document& new_document);
  void RunAttributeChangedCallback(
      Element& element,
      const QualifiedName& name,
      const std::optional<std::u16string>& old_value,
      const std::optional<std::u16string>& new_value);
  void RunFormAssociatedCallback(Element& element,
                                 HTMLFormElement* nullable_form);
  void RunFormDisabledCallback(Element& element, bool is_disabled);
  void RunFormResetCallback(Element& element);

 private:
  // Runs the constructor for an upgrade of `element`, and returns whether it
  // made `element` its result, reporting what went wrong otherwise.
  bool RunConstructor(Element& element);
  // The context of the realm that defined it, whose window's registry
  // define() was called on, as Blink keeps its ScriptState, or empty once
  // that context has gone.
  v8::MaybeLocal<v8::Context> DefinitionContext(v8::Isolate* isolate) const;
  // Blink's IsCallbackFunctionRunnable(): whether `function`, the
  // constructor or a callback, may run, its realm and the incumbent realm of
  // define() both still having their contexts, and the incumbent window's
  // document letting scripts run.
  bool IsRunnable(v8::Isolate* isolate, v8::Local<v8::Function> function) const;
  // Constructs, and gives the element that the constructor returned, or null
  // if it threw or returned no element.
  Element* CallConstructor(v8::Isolate* isolate);
  // Runs `callback` with `element` as this, reporting what it throws.
  void RunCallback(const v8::TracedReference<v8::Function>& callback,
                   Element& element,
                   std::vector<v8::Local<v8::Value>> arguments);
  // The same with the arguments that `make_arguments` makes in the callback's
  // realm, as Blink's callback converts them with its own script state, so
  // that a wrapper among them is of that realm.
  void RunCallbackMakingArguments(
      const v8::TracedReference<v8::Function>& callback,
      Element& element,
      base::FunctionRef<std::vector<v8::Local<v8::Value>>(v8::Isolate*)>
          make_arguments);

  const cppgc::Member<CustomElementRegistry> registry_;
  // The window of the relevant realm of the registry that define() was
  // called on, whose script state Blink keeps: once its context goes,
  // nothing is constructed.
  const cppgc::Member<Window> define_window_;
  // The window of the incumbent realm of define(), which Blink's callbacks
  // keep, or null.
  const cppgc::Member<Window> incumbent_window_;
  const std::u16string name_;
  const std::u16string local_name_;
  v8::TracedReference<v8::Function> constructor_;
  v8::TracedReference<v8::Function> connected_callback_;
  v8::TracedReference<v8::Function> disconnected_callback_;
  v8::TracedReference<v8::Function> connected_move_callback_;
  v8::TracedReference<v8::Function> adopted_callback_;
  v8::TracedReference<v8::Function> attribute_changed_callback_;
  v8::TracedReference<v8::Function> form_associated_callback_;
  v8::TracedReference<v8::Function> form_reset_callback_;
  v8::TracedReference<v8::Function> form_disabled_callback_;
  v8::TracedReference<v8::Function> form_state_restore_callback_;
  v8::TracedReference<v8::Function> tool_fill_callback_;
  const std::set<std::u16string> observed_attributes_;
  // What BuiltInWrapperTypeInfo() found, once asked.
  raw_ptr<const bindings::WrapperTypeInfo> built_in_wrapper_type_info_;
  const bool disable_shadow_;
  const bool disable_internals_;
  const bool form_associated_;
};

// The construction stack's entry for a constructor of `window`, as Blink's
// GetCustomElementConstructionStack() finds it: the definition and the
// element that its HTMLElement() call takes, null once taken, or nothing if
// no upgrade or createElement() runs that constructor.
struct CustomElementConstructionEntry {
  cppgc::Persistent<CustomElementDefinition> definition;
  cppgc::Persistent<Element> element;
  bool exists = false;
};
CustomElementConstructionEntry TopOfConstructionStack(
    const Window* window,
    v8::Local<v8::Object> constructor);
// Takes the element of the top entry, which HTMLElement() returns.
void TakeTopOfConstructionStack(const Window* window,
                                v8::Local<v8::Object> constructor);

// Whether the Page has ever made a definition whose formAssociated is true,
// and so may have a form-associated custom element: until then, no element
// has to hear of a change of a fieldset's disabled state.
bool MayHaveFormAssociatedCustomElements();

}  // namespace mitto

#endif  // MITTO_DOM_CUSTOM_ELEMENT_DEFINITION_H_
