// Copyright (C) 2012 Google Inc. All Rights Reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// What hears when the first element of an ID in a tree may have changed, as
// Blink's IdTargetObserver and its registry have it: each tree, a document's
// or a shadow tree's, has its registry, and an observer of an ID in it hears
// each time an element of that ID enters or leaves the tree, or gains or
// loses the ID there. A form control's form attribute observes so, to find its
// form owner again, and a shadow root its reference target.
//
// Upstream: third_party/blink/renderer/core/dom/id_target_observer.cc
// Upstream: third_party/blink/renderer/core/dom/id_target_observer_registry.cc

#ifndef MITTO_DOM_ID_TARGET_OBSERVER_H_
#define MITTO_DOM_ID_TARGET_OBSERVER_H_

#include <stddef.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Element;
class IdTargetObserverRegistry;
class Node;

class IdTargetObserver : public cppgc::GarbageCollected<IdTargetObserver> {
 public:
  IdTargetObserver(const IdTargetObserver&) = delete;
  IdTargetObserver& operator=(const IdTargetObserver&) = delete;
  virtual ~IdTargetObserver();

  virtual void Trace(cppgc::Visitor* visitor) const;

  // An element of the ID entered or left the tree, or gained or lost the ID.
  virtual void IdTargetChanged() = 0;

  // It hears no more.
  void Unregister();

  const std::u16string& id() const { return id_; }
  bool registered() const { return registered_; }

 protected:
  // Registers with the registry of the tree whose root is `scope`, a
  // document or a shadow root.
  IdTargetObserver(Node& scope, const std::u16string& id);

 private:
  friend class IdTargetObserverRegistry;

  cppgc::Member<IdTargetObserverRegistry> registry_;
  const std::u16string id_;
  bool registered_ = false;
  // Its place in its ID's bucket of the registry while registered.
  size_t place_ = 0;
};

class IdTargetObserverRegistry final
    : public cppgc::GarbageCollected<IdTargetObserverRegistry> {
 public:
  // The registry of the tree whose root is `scope`, a document or a shadow
  // root, made if `create`, else null while it has none.
  static IdTargetObserverRegistry* Of(Node& scope, bool create);

  IdTargetObserverRegistry();
  ~IdTargetObserverRegistry();

  void Trace(cppgc::Visitor* visitor) const;

  void AddObserver(IdTargetObserver& observer);
  void RemoveObserver(IdTargetObserver& observer);

  // Tells each observer of `id`, those still registered as each one's turn
  // comes, as Blink's NotifyObserversInternal() does with its copy.
  void NotifyObservers(const std::u16string& id);

  // While it tells the observers of `id`, the first element of that ID in its
  // tree, which one of them found and remembered for the others, as the tree
  // stays as it is while they hear: Blink finds it in its map of IDs, which a
  // Page does not keep. Nothing while none has, or for another ID.
  std::optional<Element*> TargetWhileNotifying(const std::u16string& id) const;
  void RememberTargetWhileNotifying(const std::u16string& id, Element* target);

 private:
  // The observers of one ID, as Blink's ObserverSet.
  struct Bucket final : public cppgc::GarbageCollected<Bucket> {
    Bucket();
    ~Bucket();
    void Trace(cppgc::Visitor* visitor) const;
    HeapVector<IdTargetObserver> observers;
  };

  // The buckets, and the place of each ID's among them, which a bucket
  // leaves once it is empty, for the next ID to take.
  HeapVector<Bucket> buckets_;
  std::map<std::u16string, size_t> bucket_of_;
  std::vector<size_t> free_buckets_;
  // The ID whose observers it tells, and the element of it that one of them
  // found.
  std::optional<std::u16string> notifying_id_;
  bool notifying_target_known_ = false;
  cppgc::Member<Element> notifying_target_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ID_TARGET_OBSERVER_H_
