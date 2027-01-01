// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_registry.cc

#include "mitto/dom/custom_element_registry.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/v8_custom_element_registry.h"
#include "mitto/bindings/v8_html_unknown_element.h"
#include "mitto/dom/custom_element.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace {

bool ThrowIfInvalidName(const std::u16string& name,
                        bindings::ExceptionState& exception_state) {
  if (IsValidCustomElementName(name)) {
    return false;
  }
  exception_state.ThrowDOMException(
      "SyntaxError", base::StrCat({"\"", base::UTF16ToUTF8(name),
                                   "\" is not a valid custom element name"}));
  return true;
}

bool ThrowIfValidName(const std::u16string& name,
                      bindings::ExceptionState& exception_state) {
  if (!IsValidCustomElementName(name)) {
    return false;
  }
  exception_state.ThrowDOMException(
      "NotSupportedError", base::StrCat({"\"", base::UTF16ToUTF8(name),
                                         "\" is a valid custom element name"}));
  return true;
}

// Blink's CollectUpgradeCandidateInNode(): `root`, if an undefined element
// of `registry`, its shadow tree, then its HTML element children, each in
// turn; an element of another namespace is not looked into. It walks with a
// stack of its own, which holds the registry of each node's tree, which an
// element has unless it keeps its own, so that a deep tree takes no native
// stack and no walk up from each element.
void CollectUpgradeCandidates(CustomElementRegistry& registry,
                              Node& root,
                              std::vector<cppgc::Persistent<Element>>& out) {
  CPPGC_PLUGIN_IGNORE(
      "The caller holds |root|, and that its tree and their registries.")
  std::vector<std::pair<Node*, CustomElementRegistry*>> pending = {
      {&root, custom_element::RegistryOfTree(root)}};
  while (!pending.empty()) {
    const auto [node, tree_registry] = pending.back();
    pending.pop_back();
    const size_t first_child = pending.size();
    for (Node* child = node->FirstChild(); child;
         child = child->NextSibling()) {
      if (child->IsElementNode() &&
          static_cast<Element*>(child)->IsHTMLElement()) {
        pending.emplace_back(child, tree_registry);
      }
    }
    std::reverse(pending.begin() + first_child, pending.end());
    if (node->IsElementNode()) {
      auto& element = static_cast<Element&>(*node);
      if (element.GetCustomElementState() == CustomElementState::kUndefined &&
          (element.KeepsCustomElementRegistry()
               ? element.CustomElementRegistry()
               : tree_registry) == &registry) {
        out.emplace_back(&element);
      }
      if (ShadowRoot* const shadow_root = element.GetShadowRoot()) {
        pending.emplace_back(shadow_root, shadow_root->CustomElementRegistry());
      }
    }
  }
}

// Blink's CustomElementUpgradeSorter, whose maps are on the stack while it
// sorts, which makes nothing on the heap: for each node, its children that
// are or hold a candidate.
using CandidateTree = std::map<Node*, std::set<Node*>>;

// The elements of `elements` that are in `document`'s tree, in its
// shadow-including tree order.
std::vector<cppgc::Persistent<Element>> SortUpgrades(
    Document& document,
    const std::vector<cppgc::Persistent<Element>>& elements) {
  CPPGC_PLUGIN_IGNORE("|elements| holds them.")
  std::set<Node*> candidates;
  CPPGC_PLUGIN_IGNORE(
      "|elements| holds them, and they the trees that they are in.")
  CandidateTree tree;
  for (const cppgc::Persistent<Element>& element : elements) {
    candidates.insert(element.Get());
    Node* node = element.Get();
    for (Node* parent = node->ParentOrShadowHostNode(); parent;
         node = parent, parent = parent->ParentOrShadowHostNode()) {
      const auto [entry, added] = tree.try_emplace(parent);
      entry->second.insert(node);
      if (!added) {
        break;
      }
    }
  }
  // Blink's Sorted(), with a stack of its own: a node's shadow root first,
  // then its element children in tree order, but for a node with one such
  // child, which goes to it with no walk of the rest.
  std::vector<cppgc::Persistent<Element>> sorted;
  CPPGC_PLUGIN_IGNORE("|document| holds its trees.")
  std::vector<Node*> pending = {&document};
  while (!pending.empty()) {
    Node* const node = pending.back();
    pending.pop_back();
    if (candidates.contains(node)) {
      sorted.emplace_back(static_cast<Element*>(node));
    }
    const auto found = tree.find(node);
    if (found == tree.end()) {
      continue;
    }
    const std::set<Node*>& children = found->second;
    const size_t first_child = pending.size();
    if (children.size() == 1) {
      pending.push_back(*children.begin());
    } else {
      if (node->IsElementNode()) {
        if (ShadowRoot* const shadow_root =
                static_cast<Element*>(node)->GetShadowRoot();
            shadow_root && children.contains(shadow_root)) {
          pending.push_back(shadow_root);
        }
      }
      for (Node* child = node->FirstChild();
           child && pending.size() - first_child < children.size();
           child = child->NextSibling()) {
        if (child->IsElementNode() && children.contains(child)) {
          pending.push_back(child);
        }
      }
    }
    std::reverse(pending.begin() + first_child, pending.end());
  }
  return sorted;
}

}  // namespace

// static
CustomElementRegistry* CustomElementRegistry::Create(Window& owner) {
  return bindings::MakeGarbageCollected<CustomElementRegistry>(
      /*is_global=*/true, &owner);
}

// static
CustomElementRegistry* CustomElementRegistry::Create() {
  Window& window = Window::Current();
  if (window.HasDocument()) {
    window.GetDocument().SetScopedCustomElementRegistryUsed();
  }
  return bindings::MakeGarbageCollected<CustomElementRegistry>(
      /*is_global=*/false, &window);
}

CustomElementRegistry::CustomElementRegistry(bool is_global, Window* owner)
    : is_global_(is_global), owner_(owner) {}

CustomElementRegistry::~CustomElementRegistry() = default;

const bindings::WrapperTypeInfo* CustomElementRegistry::GetWrapperTypeInfo()
    const {
  return &bindings::V8CustomElementRegistry::kWrapperTypeInfo;
}

CustomElementRegistry::CandidateSet::CandidateSet(const std::u16string& name)
    : name(name) {}

CustomElementRegistry::CandidateSet::~CandidateSet() = default;

void CustomElementRegistry::CandidateSet::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(elements);
}

void CustomElementRegistry::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(owner_);
  visitor->Trace(definitions_);
  visitor->Trace(candidates_);
  visitor->Trace(when_defined_resolvers_);
  visitor->Trace(associated_documents_);
  bindings::ScriptWrappable::Trace(visitor);
}

void CustomElementRegistry::Define(
    const std::u16string& name,
    v8::Local<v8::Function> constructor,
    const bindings::ElementDefinitionOptions& options,
    bindings::ExceptionState& exception_state) {
  // Blink's DefineInternal(), its checks in its order.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (!constructor->IsConstructor()) {
    exception_state.ThrowTypeError("constructor argument is not a constructor");
    return;
  }
  if (ThrowIfInvalidName(name, exception_state)) {
    return;
  }
  if (DefinitionForName(name)) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        base::StrCat({"the name \"", base::UTF16ToUTF8(name),
                      "\" has already been used with this registry"}));
    return;
  }
  if (DefinitionForConstructor(constructor)) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "this constructor has already been used with this registry");
    return;
  }
  std::u16string local_name = name;
  if (options.extends) {
    const std::u16string& extends = *options.extends;
    if (ThrowIfValidName(extends, exception_state)) {
      return;
    }
    // A name of no interface but HTMLUnknownElement, which the factory makes
    // in the window's document.
    const Document* const document =
        owner_ && owner_->HasDocument() ? &owner_->GetDocument() : nullptr;
    if (!document ||
        CreateHTMLElement(const_cast<Document&>(*document), extends)
                ->GetWrapperTypeInfo() ==
            &bindings::V8HTMLUnknownElement::kWrapperTypeInfo) {
      exception_state.ThrowDOMException(
          "NotSupportedError", base::StrCat({"\"", base::UTF16ToUTF8(extends),
                                             "\" is an HTMLUnknownElement"}));
      return;
    }
    local_name = extends;
  }
  if (element_definition_is_running_) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "an element definition is already being processed");
    return;
  }
  CustomElementDefinitionProperties properties;
  {
    element_definition_is_running_ = true;
    const bool read = ReadDefinitionProperties(isolate, constructor, properties,
                                               exception_state);
    element_definition_is_running_ = false;
    if (!read) {
      return;
    }
  }
  if (owner_ && !owner_->HasContext()) {
    return;
  }
  CustomElementDefinition* const definition =
      bindings::MakeGarbageCollected<CustomElementDefinition>(
          isolate, *this, name, local_name, constructor, properties);
  const cppgc::Persistent<CustomElementDefinition> held(definition);
  definition_by_name_.emplace(name, definitions_.size());
  definitions_by_constructor_hash_.emplace(constructor->GetIdentityHash(),
                                           definitions_.size());
  definitions_.push_back(definition);
  // Each candidate still in the window's document gets an upgrade reaction,
  // which runs once define() returns.
  for (const cppgc::Persistent<Element>& candidate :
       CollectCandidates(name, local_name)) {
    definition->EnqueueUpgradeReaction(*candidate);
  }
  // The promise leaves its slot, which the last one takes, before it is
  // resolved.
  if (const auto found = when_defined_index_.find(name);
      found != when_defined_index_.end()) {
    const size_t slot = found->second;
    const cppgc::Persistent<bindings::ScriptPromiseResolver> resolver =
        when_defined_resolvers_[slot];
    when_defined_index_.erase(found);
    const size_t last = when_defined_resolvers_.size() - 1;
    if (slot != last) {
      when_defined_resolvers_.set(slot, when_defined_resolvers_[last]);
      when_defined_names_[slot] = std::move(when_defined_names_[last]);
      when_defined_index_[when_defined_names_[slot]] = slot;
    }
    when_defined_resolvers_.pop_back();
    when_defined_names_.pop_back();
    resolver->Resolve(isolate, constructor);
  }
}

v8::Local<v8::Value> CustomElementRegistry::Get(const std::u16string& name) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (CustomElementDefinition* const definition = DefinitionForName(name)) {
    return definition->Constructor(isolate);
  }
  return v8::Undefined(isolate);
}

std::optional<std::u16string> CustomElementRegistry::GetName(
    v8::Local<v8::Function> constructor) {
  if (CustomElementDefinition* const definition =
          DefinitionForConstructor(constructor)) {
    return definition->GetName();
  }
  return std::nullopt;
}

v8::Local<v8::Promise> CustomElementRegistry::WhenDefined(
    const std::u16string& name,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (ThrowIfInvalidName(name, exception_state)) {
    return v8::Local<v8::Promise>();
  }
  // A promise of the registry's relevant realm, as Blink's ScriptState for
  // the call is.
  const v8::Context::Scope receiver_realm(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  if (CustomElementDefinition* const definition = DefinitionForName(name)) {
    return bindings::PromiseResolve(isolate, definition->Constructor(isolate));
  }
  if (const auto found = when_defined_index_.find(name);
      found != when_defined_index_.end()) {
    return when_defined_resolvers_[found->second]->Promise(isolate);
  }
  bindings::ScriptPromiseResolver* const resolver =
      bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(isolate);
  when_defined_index_.emplace(name, when_defined_resolvers_.size());
  when_defined_names_.push_back(name);
  when_defined_resolvers_.push_back(resolver);
  return resolver->Promise(isolate);
}

void CustomElementRegistry::Upgrade(Node* root) {
  std::vector<cppgc::Persistent<Element>> candidates;
  CollectUpgradeCandidates(*this, *root, candidates);
  for (const cppgc::Persistent<Element>& candidate : candidates) {
    custom_element::TryToUpgrade(*candidate, this);
  }
}

void CustomElementRegistry::Initialize(
    Node* root,
    bindings::ExceptionState& exception_state) {
  // A window's registry initializes only its own document's nodes.
  if (IsGlobalRegistry() &&
      root->GetDocument().CustomElementRegistry() != this) {
    exception_state.ThrowDOMException(
        "NotSupportedError",
        "The registry provided is a global registry from another document");
    return;
  }
  // The root's document, which may be another window's, has used a scoped
  // registry.
  if (!IsGlobalRegistry()) {
    root->GetDocument().SetScopedCustomElementRegistryUsed();
  }
  if (root->IsDocumentNode()) {
    auto* const document = static_cast<Document*>(root);
    if (!document->CustomElementRegistry()) {
      document->SetCustomElementRegistry(this);
    }
  } else if (root->IsShadowRoot()) {
    auto* const shadow_root = static_cast<ShadowRoot*>(root);
    if (!shadow_root->CustomElementRegistry()) {
      shadow_root->SetCustomElementRegistry(RegistryAssignment::kExplicit,
                                            this);
    }
  }
  // Each element of the root's tree, in tree order, which neither giving a
  // registry nor queuing an upgrade changes. The tree's registry, which an
  // element has unless it keeps its own, is found once.
  CustomElementRegistry* const tree_registry =
      custom_element::RegistryOfTree(*root);
  for (Node* node = root; node; node = node->NextInTree(root)) {
    if (!node->IsElementNode()) {
      continue;
    }
    auto& element = static_cast<Element&>(*node);
    CustomElementRegistry* registry =
        element.KeepsCustomElementRegistry() &&
                element.GetDocument().ScopedCustomElementRegistryUsed()
            ? element.CustomElementRegistry()
            : tree_registry;
    if (!registry) {
      // Element::SetCustomElementRegistry(), with the tree's registry known:
      // the element needs not keep the tree's.
      if (tree_registry == this) {
        element.ForgetCustomElementRegistry();
      } else {
        element.SetCustomElementRegistry(RegistryAssignment::kExplicit, this,
                                         /*always_retain=*/true);
      }
      registry = this;
      if (!IsGlobalRegistry()) {
        AssociatedWith(element.GetDocument());
      }
    }
    if (registry != this) {
      continue;
    }
    if (element.GetCustomElementState() == CustomElementState::kUndefined) {
      custom_element::TryToUpgrade(element, this);
    }
  }
}

void CustomElementRegistry::AssociatedWith(Document& document) {
  for (size_t i = 0; i < associated_documents_.size(); ++i) {
    if (associated_documents_[i] == &document) {
      return;
    }
  }
  // Documents that the collector took leave nulls, which go as the next one
  // joins.
  associated_documents_.EraseIf([](const Document* other) { return !other; });
  associated_documents_.push_back(&document);
}

CustomElementDefinition* CustomElementRegistry::DefinitionFor(
    const std::u16string& name,
    const std::u16string& local_name) {
  CustomElementDefinition* definition = DefinitionForName(local_name);
  if (!definition) {
    definition = DefinitionForName(name);
  }
  if (definition && definition->LocalName() == local_name) {
    return definition;
  }
  return nullptr;
}

CustomElementDefinition* CustomElementRegistry::DefinitionForName(
    const std::u16string& name) {
  const auto found = definition_by_name_.find(name);
  return found == definition_by_name_.end() ? nullptr
                                            : definitions_[found->second];
}

CustomElementDefinition* CustomElementRegistry::DefinitionForConstructor(
    v8::Local<v8::Object> constructor) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const auto [first, last] = definitions_by_constructor_hash_.equal_range(
      constructor->GetIdentityHash());
  for (auto entry = first; entry != last; ++entry) {
    CustomElementDefinition* const definition = definitions_[entry->second];
    if (definition->Constructor(isolate) == constructor) {
      return definition;
    }
  }
  return nullptr;
}

void CustomElementRegistry::AddCandidate(Element& element) {
  if (element.UpgradeCandidateOf() == this) {
    return;
  }
  std::u16string name = element.LocalName();
  if (!IsValidCustomElementName(name) && element.IsValue()) {
    name = *element.IsValue();
  }
  if (DefinitionForName(name)) {
    return;
  }
  CandidateSet* set;
  if (const auto found = candidate_set_by_name_.find(name);
      found != candidate_set_by_name_.end()) {
    set = candidates_[found->second];
  } else {
    set = bindings::MakeGarbageCollected<CandidateSet>(name);
    candidate_set_by_name_.emplace(name, candidates_.size());
    candidates_.push_back(set);
  }
  // Elements that the collector took leave nulls, and one that went to
  // another registry and came back is in twice: each goes once the set has
  // doubled since they last went, as Blink's set holds an element once.
  if (set->elements.size() >= set->compact_at) {
    CPPGC_PLUGIN_IGNORE("Nothing is allocated on the C++ heap meanwhile.")
    std::set<const Element*> seen;
    set->elements.EraseIf([this, &seen](const Element* other) {
      return !other || other->UpgradeCandidateOf() != this ||
             !seen.insert(other).second;
    });
    set->compact_at = std::max<size_t>(64, set->elements.size() * 2);
  }
  set->elements.push_back(&element);
  element.SetUpgradeCandidateOf(this);
}

std::vector<cppgc::Persistent<Element>>
CustomElementRegistry::CollectCandidates(const std::u16string& name,
                                         const std::u16string& local_name) {
  std::vector<cppgc::Persistent<Element>> matching;
  const auto found = candidate_set_by_name_.find(name);
  if (found == candidate_set_by_name_.end()) {
    return matching;
  }
  const size_t index = found->second;
  const cppgc::Persistent<CandidateSet> set(candidates_[index]);
  candidate_set_by_name_.erase(found);
  // The last set takes the place of this one.
  if (index + 1 != candidates_.size()) {
    CandidateSet* const last = candidates_.back();
    candidates_.set(index, last);
    candidate_set_by_name_[last->name] = index;
  }
  candidates_.pop_back();
  // Held strongly before anything that may make an object on the heap, such
  // as finding an element's registry, lets the collector clear a weak entry.
  std::vector<cppgc::Persistent<Element>> live;
  for (size_t i = 0; i < set->elements.size(); ++i) {
    if (Element* const element = set->elements[i]) {
      live.emplace_back(element);
    }
  }
  for (const cppgc::Persistent<Element>& held : live) {
    Element* const element = held.Get();
    // An entry for a registry the element has since gone to waits there.
    if (element->UpgradeCandidateOf() != this) {
      continue;
    }
    element->SetUpgradeCandidateOf(nullptr);
    // Blink's CustomElementDescriptor::Matches(), and this registry's.
    if (element->LocalName() != local_name ||
        element->TagQName().namespace_uri != html_names::kXhtmlNamespace ||
        (name != local_name && element->IsValue() != name) ||
        custom_element::RegistryOf(*element) != this) {
      continue;
    }
    matching.emplace_back(element);
  }
  if (matching.empty()) {
    return {};
  }
  // Those in each associated document that is its window's current one, in
  // its tree order, document after document.
  std::vector<cppgc::Persistent<Document>> documents;
  for (size_t i = 0; i < associated_documents_.size(); ++i) {
    if (Document* const document = associated_documents_[i]) {
      documents.emplace_back(document);
    }
  }
  // Each document's candidates, sorted once each.
  CPPGC_PLUGIN_IGNORE(
      "|matching| holds the elements, and they their documents.")
  std::map<const Document*, std::vector<cppgc::Persistent<Element>>>
      by_document;
  for (const cppgc::Persistent<Element>& element : matching) {
    by_document[&element->GetDocument()].push_back(element);
  }
  std::vector<cppgc::Persistent<Element>> sorted;
  for (const cppgc::Persistent<Document>& document : documents) {
    // Blink's GetFrame(): the window has it, as its current document.
    const Window* const window = document->DefaultView();
    const auto group = by_document.find(document.Get());
    if (group == by_document.end() || !window || !window->HasContext() ||
        !window->HasDocument() || &window->GetDocument() != document.Get()) {
      continue;
    }
    for (cppgc::Persistent<Element>& element :
         SortUpgrades(*document, group->second)) {
      sorted.push_back(std::move(element));
    }
  }
  return sorted;
}

}  // namespace mitto
