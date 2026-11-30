// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's CustomStateSet, ElementInternals.states, as Blink keeps
// one: the custom element's states in the order they were added, which
// :state() matches. Its iterators see the changes made while they run, as
// Blink's CustomStateIterationSource does, one that a deletion before it moves
// back.
//
// Upstream: third_party/blink/renderer/core/html/custom/custom_state_set.cc

#ifndef MITTO_DOM_CUSTOM_STATE_SET_H_
#define MITTO_DOM_CUSTOM_STATE_SET_H_

#include <stddef.h>

#include <string>
#include <vector>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ExceptionState;
class PairIterationSource;
}  // namespace bindings

class Element;

class CustomStateSet final : public bindings::ScriptWrappable {
 public:
  explicit CustomStateSet(Element& element);
  ~CustomStateSet() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: add(), and the setlike's.
  void Add(const std::u16string& value,
           bindings::ExceptionState& exception_state);
  size_t size() const { return list_.size(); }
  bool Has(const std::u16string& value) const;
  bool DeleteForBinding(const std::u16string& value);
  void ClearForBinding();
  bindings::PairIterationSource* CreateIterationSource();

 private:
  class IterationSource;

  // The element whose states they are, as Blink keeps it for the style that
  // they change.
  const cppgc::Member<Element> element_;
  std::vector<std::u16string> list_;
  WeakHeapVector<IterationSource> iterators_;
  // How many iterators the set holds before the ones that the collector took
  // go, which doubles as they do.
  size_t compact_iterators_at_ = 16;
};

}  // namespace mitto

#endif  // MITTO_DOM_CUSTOM_STATE_SET_H_
