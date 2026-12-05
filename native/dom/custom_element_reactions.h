// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's custom element reactions, as Blink keeps them: each
// element's queue of reactions, an upgrade or a lifecycle callback with its
// arguments; the stack of element queues, one for each call of a binding with
// [CEReactions] that has queued one, which runs the queue's reactions once the
// call returns; and the backup element queue, for a reaction queued with no
// such call, which a microtask runs.
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_reaction.cc
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_reaction_factory.cc
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_reaction_queue.cc
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_reaction_stack.cc
// Upstream: third_party/blink/renderer/core/html/custom/ce_reactions_scope.cc

#ifndef MITTO_DOM_CUSTOM_ELEMENT_REACTIONS_H_
#define MITTO_DOM_CUSTOM_ELEMENT_REACTIONS_H_

#include <stddef.h>

#include <optional>
#include <string>

#include "base/memory/raw_ptr_exclusion.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-forward.h"

namespace mitto {

class CustomElementDefinition;
class Document;
class Element;
class HTMLFormElement;

class CustomElementReaction final
    : public cppgc::GarbageCollected<CustomElementReaction> {
 public:
  enum class Kind {
    kUpgrade,
    kConnected,
    kDisconnected,
    kConnectedMove,
    kAdopted,
    kAttributeChanged,
    kFormAssociated,
    kFormDisabled,
    kFormReset,
  };

  static CustomElementReaction* CreateUpgrade(
      CustomElementDefinition& definition);
  static CustomElementReaction* CreateCallback(
      Kind kind,
      CustomElementDefinition& definition);
  static CustomElementReaction* CreateAdopted(
      CustomElementDefinition& definition,
      Document& old_document,
      Document& new_document);
  static CustomElementReaction* CreateAttributeChanged(
      CustomElementDefinition& definition,
      const QualifiedName& name,
      const std::optional<std::u16string>& old_value,
      const std::optional<std::u16string>& new_value);
  // formAssociatedCallback with the new form owner, or null.
  static CustomElementReaction* CreateFormAssociated(
      CustomElementDefinition& definition,
      HTMLFormElement* nullable_form);
  // formDisabledCallback with the new disabled state.
  static CustomElementReaction* CreateFormDisabled(
      CustomElementDefinition& definition,
      bool is_disabled);

  CustomElementReaction(Kind kind, CustomElementDefinition& definition);
  ~CustomElementReaction();

  void Trace(cppgc::Visitor* visitor) const;

  // Upgrades `element` or runs the callback for it.
  void Invoke(Element& element);

 private:
  const Kind kind_;
  const cppgc::Member<CustomElementDefinition> definition_;
  cppgc::Member<Document> old_document_;
  cppgc::Member<Document> new_document_;
  QualifiedName name_;
  std::optional<std::u16string> old_value_;
  std::optional<std::u16string> new_value_;
  cppgc::Member<HTMLFormElement> form_;
  bool is_disabled_ = false;
};

// An element's custom element reaction queue.
class CustomElementReactionQueue final
    : public cppgc::GarbageCollected<CustomElementReactionQueue> {
 public:
  CustomElementReactionQueue();
  ~CustomElementReactionQueue();

  void Trace(cppgc::Visitor* visitor) const;

  void Add(CustomElementReaction& reaction);
  // Runs each reaction in turn, those that the reactions add too, then
  // empties it.
  void InvokeReactions(Element& element);
  void Clear();
  bool IsEmpty() const { return reactions_.empty(); }

 private:
  HeapVector<CustomElementReaction> reactions_;
  size_t index_ = 0;
};

namespace custom_element_reactions {

// Blink's CustomElement::Enqueue(): `reaction` goes to `element`'s queue, and
// the element to the current element queue, that of the innermost call with
// [CEReactions], or to the backup element queue.
void Enqueue(Element& element, CustomElementReaction& reaction);

// Empties `element`'s queue, as a failed upgrade does.
void ClearQueue(Element& element);

}  // namespace custom_element_reactions

// Blink's CEReactionsScope, which the bindings make around the call of a
// member with [CEReactions]: the first reaction queued while it lasts pushes
// an element queue, which it runs and pops when it ends. An exception that
// the call throws waits until then.
class CEReactionsScope final {
 public:
  explicit CEReactionsScope(v8::Isolate* isolate);
  CEReactionsScope(const CEReactionsScope&) = delete;
  CEReactionsScope& operator=(const CEReactionsScope&) = delete;
  ~CEReactionsScope();

  // The innermost, or null.
  static CEReactionsScope* Current();

  // Queues `reaction` for `element` in this scope's element queue, which it
  // pushes first if it has none yet.
  void EnqueueToCurrentQueue(Element& element, CustomElementReaction& reaction);

 private:
  // A scope lives on the stack, inside the one before it.
  RAW_PTR_EXCLUSION CEReactionsScope* const previous_;
  bool pushed_ = false;
  v8::TryCatch try_catch_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CUSTOM_ELEMENT_REACTIONS_H_
