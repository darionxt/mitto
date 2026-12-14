// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The CSS Custom Highlight API's HighlightRegistry, CSS.highlights, as Blink's:
// one for each window, made the first time a page asks for it, which maps a
// name to a Highlight, in the order the names were set. Setting a name again
// replaces its Highlight in place. Each entry keeps the count of the setting
// that made it, which Chrome's painting reads to stack Highlights of one
// priority. Its iterators see the changes made while they run, as Blink's live
// iteration source does. highlightsFromPoint() hit-tests the layout, which a
// Page does not have, so it stays a Known Gap.
//
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.cc
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry.h
// Upstream: third_party/blink/renderer/core/highlight/highlight_registry_map_entry.h

#ifndef MITTO_DOM_HIGHLIGHT_REGISTRY_H_
#define MITTO_DOM_HIGHLIGHT_REGISTRY_H_

#include <stddef.h>
#include <stdint.h>

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
class PairIterationSource;
}  // namespace bindings

class Highlight;
class Window;

class HighlightRegistry final : public bindings::ScriptWrappable {
 public:
  // The registry of `window`, which it makes the first time, as Blink's
  // HighlightRegistry::From() makes the window's supplement.
  static HighlightRegistry* From(Window& window);

  HighlightRegistry();
  ~HighlightRegistry() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: its maplike's. highlightsFromPoint() is a
  // Known Gap.
  size_t size() const { return highlights_.size(); }
  bool GetMapEntry(const std::u16string& key, Highlight*& value) const;
  bool Has(const std::u16string& key) const;
  void SetForBinding(const std::u16string& key,
                     Highlight* value,
                     bindings::ExceptionState& exception_state);
  bool DeleteForBinding(const std::u16string& key);
  void ClearForBinding();
  bindings::PairIterationSource* CreateIterationSource();

 private:
  // HighlightRegistryMapEntry.
  class Entry final : public cppgc::GarbageCollected<Entry> {
   public:
    Entry(const std::u16string& name,
          Highlight* highlight,
          uint64_t registration_position);
    ~Entry();

    void Trace(cppgc::Visitor* visitor) const;

    const std::u16string name;
    cppgc::Member<Highlight> highlight;
    uint64_t registration_position;
  };
  class IterationSource;

  Entry* Find(const std::u16string& name) const;
  // Leaves out the iterators that the collector took and those that have run
  // out, which a change does not concern.
  void PruneIterators();

  HeapVector<Entry> highlights_;
  // The entries of `highlights_` by name, untraced, so that a name is found
  // without a scan, as Blink's HeapLinkedHashSet finds it.
  absl::flat_hash_map<std::u16string, Entry*> entries_by_name_;
  WeakHeapVector<IterationSource> iterators_;
  // When CreateIterationSource() next prunes `iterators_`.
  size_t prune_iterators_at_ = 16;
  // How many settings of a name it has had.
  uint64_t highlights_registered_ = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_HIGHLIGHT_REGISTRY_H_
