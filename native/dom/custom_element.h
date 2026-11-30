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

#include "mitto/dom/qualified_name.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
struct WrapperTypeInfo;
}  // namespace bindings

class CustomElementRegistry;
class Document;
class Element;
class Node;

namespace custom_element {

// The registry that `element` looks its definition up in: that of its tree,
// the shadow root's or the document's, as Blink's
// Element::customElementRegistry() gives it while no element has a registry
// of its own.
CustomElementRegistry* RegistryOf(const Element& element);

// Blink's Document::CreateElement() for an element of `name`, of the HTML
// namespace, whose is value is `is`: the element of the definition that the
// document's registry has for it, which createElement() constructs now and
// the parser and cloning leave to an upgrade reaction, `asynchronous`; or an
// element that is undefined, for a valid custom element name or an is value,
// and else uncustomized.
Element* CreateElement(Document& document,
                       const QualifiedName& name,
                       const std::optional<std::u16string>& is,
                       bool asynchronous);

// Blink's TryToUpgrade(), for an undefined element that is connected or that
// upgrade() names: an upgrade reaction if its registry has its definition.
void TryToUpgrade(Element& element);
// The same with `registry`, the element's, which the caller knows.
void TryToUpgrade(Element& element, CustomElementRegistry* registry);

// The registry of the elements of `node`'s tree, as RegistryOf() gives it
// for each of them.
CustomElementRegistry* RegistryOfTree(const Node& node);

// The callbacks that changes of the DOM queue for a custom element, as
// Blink's CustomElement::Enqueue...Callback() queue them: each only if the
// element's definition has that callback, and for attributeChangedCallback,
// observes that attribute. A move with moveBefore() that the definition has
// no connectedMoveCallback for queues disconnectedCallback and then
// connectedCallback.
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

// V8HTMLConstructor::HtmlConstructor(): the HTMLElement() call of the
// constructor of an element of `wrapper_type_info`'s interface, which takes
// the element that an upgrade or createElement() waits for, or makes one,
// and gives it the prototype of new.target.
void HTMLConstructor(const v8::FunctionCallbackInfo<v8::Value>& info,
                     const bindings::WrapperTypeInfo& wrapper_type_info);

}  // namespace custom_element
}  // namespace mitto

#endif  // MITTO_DOM_CUSTOM_ELEMENT_H_
