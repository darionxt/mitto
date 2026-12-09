// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's CustomElementRegistry, the window's customElements,
// which document.customElementRegistry gives too, as Blink's: its
// definitions by name and by constructor, define(), get(), getName(),
// whenDefined(), upgrade() and initialize(). A registry that new
// CustomElementRegistry() makes is scoped, of the window that made it, and
// the elements, shadow roots and documents that keep it look their
// definitions up in it (element.h).
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_registry.cc

#ifndef MITTO_DOM_CUSTOM_ELEMENT_REGISTRY_H_
#define MITTO_DOM_CUSTOM_ELEMENT_REGISTRY_H_

#include <stddef.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

namespace bindings {
class ExceptionState;
class ScriptPromiseResolver;
}  // namespace bindings

class CustomElementDefinition;
class Element;
class Node;
class Window;

class CustomElementRegistry final : public bindings::ScriptWrappable {
 public:
  // A window's registry, as Blink's global custom element registry.
  static CustomElementRegistry* Create(Window& owner);
  // new CustomElementRegistry(): a scoped registry, of the current window,
  // whose document has used one then.
  static CustomElementRegistry* Create();

  CustomElementRegistry(bool is_global, Window* owner);
  ~CustomElementRegistry() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // Whether it is a window's, as Blink's IsGlobalRegistry().
  bool IsGlobalRegistry() const { return is_global_; }
  // The window it is of, or null.
  const Window* GetOwnerWindow() const { return owner_.Get(); }

  // The members of the interface.
  void Define(const std::u16string& name,
              v8::Local<v8::Function> constructor,
              const bindings::ElementDefinitionOptions& options,
              bindings::ExceptionState& exception_state);
  v8::Local<v8::Value> Get(const std::u16string& name);
  std::optional<std::u16string> GetName(v8::Local<v8::Function> constructor);
  v8::Local<v8::Promise> WhenDefined(const std::u16string& name,
                                     bindings::ExceptionState& exception_state);
  void Upgrade(Node* root);
  // Blink's initialize(): gives `root`, a document or shadow root of none,
  // and the elements of its tree that have none, this registry, and tries
  // to upgrade those of its tree that have it.
  void Initialize(Node* root, bindings::ExceptionState& exception_state);

  // What the DOM uses.
  // Blink's DefinitionFor(): the definition of the name, `name` being the is
  // value or the local name, whose local name is `local_name`, or null.
  CustomElementDefinition* DefinitionFor(const std::u16string& name,
                                         const std::u16string& local_name);
  CustomElementDefinition* DefinitionForName(const std::u16string& name);
  CustomElementDefinition* DefinitionForConstructor(
      v8::Local<v8::Object> constructor);
  // Blink's AddCandidate(): `element`, undefined and with no definition yet,
  // waits for one of its name, which upgrades it if it is still in the
  // window's document then.
  void AddCandidate(Element& element);
  // Blink's AssociatedWith(): `document` joins the documents in whose trees
  // a definition finds this registry's candidates, as the window's
  // document does.
  void AssociatedWith(Document& document);

 private:
  // The elements that wait for a definition of `name`, held weakly.
  class CandidateSet final : public cppgc::GarbageCollected<CandidateSet> {
   public:
    explicit CandidateSet(const std::u16string& name);
    ~CandidateSet();
    void Trace(cppgc::Visitor* visitor) const;

    const std::u16string name;
    WeakHeapVector<Element> elements;
    size_t compact_at = 64;
  };

  // Blink's CollectCandidates(): takes the candidates of `name`, and gives
  // those that a definition of `name` and `local_name` of this registry
  // takes, in shadow-including tree order of each document associated with
  // it that is its window's current one, in turn.
  std::vector<cppgc::Persistent<Element>> CollectCandidates(
      const std::u16string& name,
      const std::u16string& local_name);

  const bool is_global_;
  const cppgc::Member<Window> owner_;
  HeapVector<CustomElementDefinition> definitions_;
  // Where each definition is in definitions_, by name and by the identity
  // hash of its constructor, as Blink's maps find them.
  std::map<std::u16string, size_t> definition_by_name_;
  std::multimap<int, size_t> definitions_by_constructor_hash_;
  // The sets of candidates, each found by its name.
  HeapVector<CandidateSet> candidates_;
  std::map<std::u16string, size_t> candidate_set_by_name_;
  // whenDefined()'s promises of names that have no definition yet.
  // whenDefined()'s promises of names that have no definition yet, each at
  // its slot, which the index finds by name.
  std::vector<std::u16string> when_defined_names_;
  HeapVector<bindings::ScriptPromiseResolver> when_defined_resolvers_;
  std::map<std::u16string, size_t> when_defined_index_;
  // Blink's element_definition_is_running_: a define() reads properties.
  bool element_definition_is_running_ = false;
  // Blink's associated documents, held weakly, each once.
  WeakHeapVector<Document> associated_documents_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CUSTOM_ELEMENT_REGISTRY_H_
