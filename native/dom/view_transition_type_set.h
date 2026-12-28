// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS View Transitions' ViewTransitionTypeSet, the types of a view transition,
// as Blink keeps one: strings in the order in which they were added, which
// :active-view-transition-type() matches while the transition is active. Its
// iterators see the changes made while they run, one that a deletion before it
// moves back.
//
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_type_set.cc
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_type_set.h

#ifndef MITTO_DOM_VIEW_TRANSITION_TYPE_SET_H_
#define MITTO_DOM_VIEW_TRANSITION_TYPE_SET_H_

#include <stddef.h>

#include <string>
#include <string_view>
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

class ViewTransitionRun;

class ViewTransitionTypeSet final : public bindings::ScriptWrappable {
 public:
  // IsValidType(): whether a selector may match `type`. A script may add any.
  static bool IsValidType(std::u16string_view type);

  // `run` hears of each change, or is null for a transition that has ended.
  ViewTransitionTypeSet(ViewTransitionRun* run,
                        const std::vector<std::u16string>& types);
  ~ViewTransitionTypeSet() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface: add(), and the setlike's.
  void Add(const std::u16string& value,
           bindings::ExceptionState& exception_state);
  size_t size() const { return types_.size(); }
  bool Has(const std::u16string& value) const;
  bool DeleteForBinding(const std::u16string& value);
  void ClearForBinding();
  bindings::PairIterationSource* CreateIterationSource();

 private:
  class IterationSource;

  void AddInternal(const std::u16string& type);
  void DidChange();

  // Weak, as a page may keep the set alone.
  const cppgc::WeakMember<ViewTransitionRun> run_;
  std::vector<std::u16string> types_;
  WeakHeapVector<IterationSource> iterators_;
  // How many iterators the set holds before the ones that the collector took
  // go, which doubles as they do.
  size_t compact_iterators_at_ = 16;
};

}  // namespace mitto

#endif  // MITTO_DOM_VIEW_TRANSITION_TYPE_SET_H_
