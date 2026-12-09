// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the DOM does with custom elements, as Blink's CustomElement and
// V8HTMLConstructor do it: the registry an element looks its definition up
// in, an element made for a name that a definition may take, the upgrade an
// undefined element tries once it is connected, and the HTMLElement() call
// of a custom element's constructor (custom_element_definition.h,
// custom_element_registry.h).
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_element.cc
// Upstream: third_party/blink/renderer/bindings/core/v8/v8_html_constructor.cc

#ifndef MITTO_DOM_CUSTOM_ELEMENT_H_
#define MITTO_DOM_CUSTOM_ELEMENT_H_

#include <optional>
#include <string>
#include <vector>

#include "base/memory/stack_allocated.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
struct WrapperTypeInfo;
}  // namespace bindings

class CustomElementRegistry;
class Document;
class Element;
class HTMLFormElement;
class Node;

namespace custom_element {

// The registry that `element` looks its definition up in, its own, as
// Blink's Element::customElementRegistry() gives it (element.h).
CustomElementRegistry* RegistryOf(const Element& element);

// Blink's Document::CreateElement() for an element of `name`, of the HTML
// namespace, whose is value is `is`: the element of the definition that
// `registry` has for it, which createElement() constructs now and the parser
// and cloning leave to an upgrade reaction, `asynchronous`; or an element
// that is undefined, for a valid custom element name or an is value, and
// else uncustomized, which keeps `registry`.
Element* CreateElement(Document& document,
                       const QualifiedName& name,
                       const std::optional<std::u16string>& is,
                       bool asynchronous,
                       CustomElementRegistry* registry);

// Gives `element`, just made with no definition, `registry` as its own, or
// with null, none while it waits for a scoped one, as Blink's
// CreateUncustomizedOrUndefinedElement() does.
void SetRegistryOfCreatedElement(Element& element,
                                 CustomElementRegistry* registry);

// Blink's TryToUpgrade(), for an undefined element that is connected or that
// upgrade() names: an upgrade reaction if its registry has its definition.
void TryToUpgrade(Element& element);
// The same with `registry`, the element's, which the caller knows.
void TryToUpgrade(Element& element, CustomElementRegistry* registry);

// The registry of `node`'s tree, the shadow root's or the document's, as
// Blink's TreeScope::customElementRegistry() gives it, which an element of
// the tree has unless it keeps one of its own.
CustomElementRegistry* RegistryOfTree(const Node& node);

// Blink's TreeScopeAdopter for registries, around a move of `root`, which
// has no parent or is about to lose it, with the elements of its tree, to
// another tree: that of `new_tree`, a node of it, or with null, the tree of
// `new_document` itself. An element that keeps no registry keeps the one
// that it had in the tree it leaves, and one that goes to another document
// takes that document's effective global registry for a window's or none,
// as do the shadow roots that go with it but those that keep theirs null.
// It does nothing before a scoped registry is used with either document.
class TreeScopeMove {
  STACK_ALLOCATED();

 public:
  TreeScopeMove(Node& root, Document& new_document, const Node* new_tree);
  TreeScopeMove(const TreeScopeMove&) = delete;
  TreeScopeMove& operator=(const TreeScopeMove&) = delete;
  ~TreeScopeMove();

  // Sets the registries, once `root` is in its new tree and document.
  void Finish();

 private:
  struct Entry {
    cppgc::Persistent<Element> element;
    cppgc::Persistent<CustomElementRegistry> registry_before;
  };

  const cppgc::Persistent<Node> root_;
  const cppgc::Persistent<Document> old_document_;
  const cppgc::Persistent<Document> new_document_;
  cppgc::Persistent<CustomElementRegistry> new_tree_registry_;
  bool handle_ = false;
  std::vector<Entry> elements_;
};

// The callbacks that changes of the DOM queue for a custom element, as
// Blink's CustomElement::Enqueue...Callback() queue them: each only if the
// element's definition has that callback, and for attributeChangedCallback,
// observes that attribute. A move with moveBefore() that the definition has
// no connectedMoveCallback for queues disconnectedCallback and then
// connectedCallback. A form-associated custom element's ElementInternals
// queues formAssociatedCallback and formDisabledCallback, and its form's
// reset() formResetCallback.
//
// formStateRestoreCallback comes with the restoration of a form's state,
// which the Runtime does not have yet (runtime.md).
void EnqueueConnectedCallback(Element& element);
void EnqueueConnectedMoveCallback(Element& element);
void EnqueueDisconnectedCallback(Element& element);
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

// V8HTMLConstructor::HtmlConstructor(): the HTMLElement() call of the
// constructor of an element of `wrapper_type_info`'s interface, which takes
// the element that an upgrade or createElement() waits for, or makes one,
// and gives it the prototype of new.target.
void HTMLConstructor(const v8::FunctionCallbackInfo<v8::Value>& info,
                     const bindings::WrapperTypeInfo& wrapper_type_info);

}  // namespace custom_element
}  // namespace mitto

#endif  // MITTO_DOM_CUSTOM_ELEMENT_H_
