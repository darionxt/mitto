// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The CSS Custom Highlight API's Highlight, as Blink's: a set of ranges, in
// the order they were added, with a priority and a type, which a page
// registers in CSS.highlights under a name. Its iterators see the changes made
// while they run, as Blink's live iteration source does. Chrome paints the
// ranges of a registered Highlight with the ::highlight() style of its name,
// which a Page, with no rendering, has nothing of.
//
// Upstream: third_party/blink/renderer/core/highlight/highlight.cc
// Upstream: third_party/blink/renderer/core/highlight/highlight.h

#ifndef MITTO_DOM_HIGHLIGHT_H_
#define MITTO_DOM_HIGHLIGHT_H_

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/live_collection_iterator.h"
#include "third_party/abseil-cpp/absl/container/flat_hash_map.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

namespace bindings {
class ExceptionState;
class PairIterationSource;
}  // namespace bindings

class AbstractRange;

class Highlight final : public bindings::ScriptWrappable {
 public:
  // new Highlight(...ranges).
  static Highlight* Create(const std::vector<AbstractRange*>& ranges);

  explicit Highlight(const std::vector<AbstractRange*>& ranges);
  ~Highlight() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: its setlike's, priority and type.
  size_t size() const { return entries_.size(); }
  bool Has(AbstractRange* range) const;
  void AddForBinding(AbstractRange* range,
                     bindings::ExceptionState& exception_state);
  bool DeleteForBinding(AbstractRange* range);
  void ClearForBinding();
  bindings::PairIterationSource* CreateIterationSource();
  int32_t Priority() const { return priority_; }
  void SetPriority(int32_t priority) { priority_ = priority; }
  // One of HighlightType's strings, which the bindings check.
  const std::u16string& Type() const { return type_; }
  void SetType(const std::u16string& type) { type_ = type; }

  // The ranges, in the order they were added, as Blink's GetRanges() gives
  // them.
  HeapValueVector<cppgc::Member<AbstractRange>> GetRanges() const;

 private:
  // A range in the list.
  class Entry;
  class IterationSource;

  void Add(AbstractRange* range);

  LiveList<Entry> entries_;
  // The entries of `entries_` by their range, untraced, so that has(), add()
  // and delete() find a range without a scan, as Blink's HeapLinkedHashSet
  // does.
  absl::flat_hash_map<const AbstractRange*, Entry*> entries_by_range_;
  int32_t priority_ = 0;
  std::u16string type_ = u"highlight";
};

}  // namespace mitto

#endif  // MITTO_DOM_HIGHLIGHT_H_
