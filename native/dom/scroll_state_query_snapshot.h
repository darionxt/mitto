// Copyright 2023 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/scroll_state_query_snapshot.h
// Upstream: third_party/blink/renderer/core/css/container_query_evaluator.h

#ifndef MITTO_DOM_SCROLL_STATE_QUERY_SNAPSHOT_H_
#define MITTO_DOM_SCROLL_STATE_QUERY_SNAPSHOT_H_

#include <stdint.h>

#include <map>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/post_layout_snapshot_client.h"
#include "mitto/layout/container_state.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ContainerQuery;
class ContainerQuerySet;
class Element;

// What a container keeps for the queries that ask for its scroll-state(): the
// state that the last frame found it in, and what each query came to with that.
class ScrollStateQuerySnapshot final
    : public cppgc::GarbageCollected<ScrollStateQuerySnapshot>,
      public PostLayoutSnapshotClient {
 public:
  struct Result {
    Result(scoped_refptr<const ContainerQuerySet> queries, bool matches);
    Result(const Result&);
    Result& operator=(const Result&);
    ~Result();

    // Keep the query.
    scoped_refptr<const ContainerQuerySet> queries;
    bool matches = false;
  };
  using Results = std::map<const ContainerQuery*, Result>;

  // The container is snapped from the start if its scroller has already told
  // others so.
  explicit ScrollStateQuerySnapshot(Element& container);
  ScrollStateQuerySnapshot(const ScrollStateQuerySnapshot&) = delete;
  ScrollStateQuerySnapshot& operator=(const ScrollStateQuerySnapshot&) = delete;
  ~ScrollStateQuerySnapshot();

  // Has `container` forget its state, as Blink does with its box as soon as a
  // style gives it none, though the box may still be here.
  static void ForgetStateOf(Element& container);

  void Trace(cppgc::Visitor* visitor) const override;

  const ContainerState& State() const { return state_; }
  const Results& GetResults() const { return results_; }

  // EvalAndAdd(): what `query`, one of `queries`, came to.
  void AddResult(const ContainerQuery& query,
                 const ContainerQuerySet& queries,
                 bool matches);

  // A query asks whether the container is snapped, which its scroller tells
  // from then on.
  void SetDependsOnSnapped();
  bool DependsOnSnapped() const { return depends_on_snapped_; }
  // A query asks for something else, which each frame finds by itself.
  void SetDependsOnBox();

  // SetPendingSnappedStateFromScrollSnapshot().
  void SetSnapped(const ContainerEdges& snapped);

  // PostLayoutSnapshotClient:
  bool UpdateSnapshot() override;
  bool ShouldScheduleNextService() const override;

 private:
  // Returns whether that is another state than so far.
  bool SetState(const ContainerState& state);

  const cppgc::Member<Element> container_;
  ContainerState state_;
  Results results_;
  // StyleEngine::ValidFrom() of the styles that asked for them.
  uint64_t valid_from_ = 0;
  bool depends_on_snapped_ = false;
  bool depends_on_box_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_SCROLL_STATE_QUERY_SNAPSHOT_H_
