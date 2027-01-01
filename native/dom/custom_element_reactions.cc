// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_reaction.cc
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_reaction_factory.cc
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_reaction_queue.cc
// Upstream: third_party/blink/renderer/core/html/custom/custom_element_reaction_stack.cc
// Upstream: third_party/blink/renderer/core/html/custom/ce_reactions_scope.cc

#include "mitto/dom/custom_element_reactions.h"

#include <memory>
#include <vector>

#include "base/check.h"
#include "base/no_destructor.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_form_element.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

namespace mitto {

namespace {

// An element queue: the elements that have reactions waiting, each as often
// as a reaction for it was queued.
using ElementQueue = std::vector<cppgc::Persistent<Element>>;

// Blink's CustomElementReactionStack, the Page's: one element queue for each
// scope that has queued a reaction, each on the heap so that one keeps its
// place while its reactions push more, and the backup element queue.
struct ReactionStack {
  std::vector<std::unique_ptr<ElementQueue>> stack;
  ElementQueue backup;
};

ReactionStack& GetStack() {
  static base::NoDestructor<ReactionStack> stack;
  return *stack;
}

CEReactionsScope* g_top_of_stack = nullptr;

void EnqueueTo(ElementQueue& queue,
               Element& element,
               CustomElementReaction& reaction) {
  queue.emplace_back(&element);
  element.EnsureReactionQueue().Add(reaction);
}

// Runs the reactions of each element of `queue` in turn, the elements that
// its reactions add to it too; an element whose reactions ran is skipped.
void InvokeReactions(ElementQueue& queue) {
  for (size_t i = 0; i < queue.size(); ++i) {
    const cppgc::Persistent<Element> element = queue[i];
    CustomElementReactionQueue* const reactions = element->GetReactionQueue();
    if (!reactions) {
      continue;
    }
    const cppgc::Persistent<CustomElementReactionQueue> held(reactions);
    reactions->InvokeReactions(*element);
    CHECK(reactions->IsEmpty());
    element->ClearReactionQueue();
  }
}

void InvokeBackupQueue(void*) {
  ElementQueue& backup = GetStack().backup;
  InvokeReactions(backup);
  backup.clear();
}

}  // namespace

// static
CustomElementReaction* CustomElementReaction::CreateUpgrade(
    CustomElementDefinition& definition) {
  return bindings::MakeGarbageCollected<CustomElementReaction>(Kind::kUpgrade,
                                                               definition);
}

// static
CustomElementReaction* CustomElementReaction::CreateCallback(
    Kind kind,
    CustomElementDefinition& definition) {
  return bindings::MakeGarbageCollected<CustomElementReaction>(kind,
                                                               definition);
}

// static
CustomElementReaction* CustomElementReaction::CreateAdopted(
    CustomElementDefinition& definition,
    Document& old_document,
    Document& new_document) {
  CustomElementReaction* const reaction =
      bindings::MakeGarbageCollected<CustomElementReaction>(Kind::kAdopted,
                                                            definition);
  reaction->old_document_ = &old_document;
  reaction->new_document_ = &new_document;
  return reaction;
}

// static
CustomElementReaction* CustomElementReaction::CreateAttributeChanged(
    CustomElementDefinition& definition,
    const QualifiedName& name,
    const std::optional<std::u16string>& old_value,
    const std::optional<std::u16string>& new_value) {
  CustomElementReaction* const reaction =
      bindings::MakeGarbageCollected<CustomElementReaction>(
          Kind::kAttributeChanged, definition);
  reaction->name_ = name;
  reaction->old_value_ = old_value;
  reaction->new_value_ = new_value;
  return reaction;
}

CustomElementReaction* CustomElementReaction::CreateFormAssociated(
    CustomElementDefinition& definition,
    HTMLFormElement* nullable_form) {
  CustomElementReaction* const reaction =
      bindings::MakeGarbageCollected<CustomElementReaction>(
          Kind::kFormAssociated, definition);
  reaction->form_ = nullable_form;
  return reaction;
}

CustomElementReaction* CustomElementReaction::CreateFormDisabled(
    CustomElementDefinition& definition,
    bool is_disabled) {
  CustomElementReaction* const reaction =
      bindings::MakeGarbageCollected<CustomElementReaction>(Kind::kFormDisabled,
                                                            definition);
  reaction->is_disabled_ = is_disabled;
  return reaction;
}

CustomElementReaction::CustomElementReaction(
    Kind kind,
    CustomElementDefinition& definition)
    : kind_(kind), definition_(&definition) {}

CustomElementReaction::~CustomElementReaction() = default;

void CustomElementReaction::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(definition_);
  visitor->Trace(old_document_);
  visitor->Trace(new_document_);
  visitor->Trace(form_);
}

void CustomElementReaction::Invoke(Element& element) {
  CustomElementDefinition& definition = *definition_;
  switch (kind_) {
    case Kind::kUpgrade:
      definition.Upgrade(element);
      return;
    case Kind::kConnected:
      definition.RunConnectedCallback(element);
      return;
    case Kind::kDisconnected:
      definition.RunDisconnectedCallback(element);
      return;
    case Kind::kConnectedMove:
      definition.RunConnectedMoveCallback(element);
      return;
    case Kind::kAdopted:
      definition.RunAdoptedCallback(element, *old_document_, *new_document_);
      return;
    case Kind::kAttributeChanged:
      definition.RunAttributeChangedCallback(element, name_, old_value_,
                                             new_value_);
      return;
    case Kind::kFormAssociated:
      definition.RunFormAssociatedCallback(element, form_.Get());
      return;
    case Kind::kFormDisabled:
      definition.RunFormDisabledCallback(element, is_disabled_);
      return;
    case Kind::kFormReset:
      definition.RunFormResetCallback(element);
      return;
  }
}

CustomElementReactionQueue::CustomElementReactionQueue() = default;

CustomElementReactionQueue::~CustomElementReactionQueue() = default;

void CustomElementReactionQueue::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(reactions_);
}

void CustomElementReactionQueue::Add(CustomElementReaction& reaction) {
  reactions_.push_back(&reaction);
}

void CustomElementReactionQueue::InvokeReactions(Element& element) {
  while (index_ < reactions_.size()) {
    const cppgc::Persistent<CustomElementReaction> reaction =
        reactions_[index_];
    reactions_.set(index_++, nullptr);
    reaction->Invoke(element);
  }
  Clear();
}

void CustomElementReactionQueue::Clear() {
  index_ = 0;
  reactions_.clear();
}

namespace custom_element_reactions {

void Enqueue(Element& element, CustomElementReaction& reaction) {
  if (CEReactionsScope* const current = CEReactionsScope::Current()) {
    current->EnqueueToCurrentQueue(element, reaction);
    return;
  }
  // The backup element queue, which a microtask runs once it has anything.
  ReactionStack& stack = GetStack();
  if (stack.backup.empty()) {
    v8::Isolate::GetCurrent()->EnqueueMicrotask(&InvokeBackupQueue, nullptr);
  }
  EnqueueTo(stack.backup, element, reaction);
}

void ClearQueue(Element& element) {
  if (CustomElementReactionQueue* const reactions =
          element.GetReactionQueue()) {
    reactions->Clear();
  }
}

}  // namespace custom_element_reactions

CEReactionsScope::CEReactionsScope(v8::Isolate* isolate)
    : previous_(g_top_of_stack), try_catch_(isolate) {
  g_top_of_stack = this;
}

CEReactionsScope::~CEReactionsScope() {
  if (pushed_) {
    // The queue stays on the stack while its reactions run, so that one
    // they queue with no scope of their own joins it.
    ReactionStack& stack = GetStack();
    ElementQueue* const queue = stack.stack.back().get();
    InvokeReactions(*queue);
    stack.stack.pop_back();
  }
  if (try_catch_.HasCaught()) {
    try_catch_.ReThrow();
  }
  g_top_of_stack = previous_;
}

// static
CEReactionsScope* CEReactionsScope::Current() {
  return g_top_of_stack;
}

void CEReactionsScope::EnqueueToCurrentQueue(Element& element,
                                             CustomElementReaction& reaction) {
  ReactionStack& stack = GetStack();
  if (!pushed_) {
    stack.stack.push_back(std::make_unique<ElementQueue>());
    pushed_ = true;
  }
  EnqueueTo(*stack.stack.back(), element, reaction);
}

}  // namespace mitto
