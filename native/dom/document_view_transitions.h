// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The view transitions of a document, its own and those of its elements:
// Blink's ViewTransitionSupplement, without those of navigations.
//
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_supplement.cc
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_supplement.h
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_utils.cc

#ifndef MITTO_DOM_DOCUMENT_VIEW_TRANSITIONS_H_
#define MITTO_DOM_DOCUMENT_VIEW_TRANSITIONS_H_

#include <string>
#include <vector>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"

namespace cppgc {
class Visitor;
}  // namespace cppgc

namespace mitto {

class Document;
class Element;
class ViewTransition;
class ViewTransitionRun;

class DocumentViewTransitions final
    : public cppgc::GarbageCollected<DocumentViewTransitions> {
 public:
  explicit DocumentViewTransitions(Document& document);
  DocumentViewTransitions(const DocumentViewTransitions&) = delete;
  DocumentViewTransitions& operator=(const DocumentViewTransitions&) = delete;
  ~DocumentViewTransitions();

  void Trace(cppgc::Visitor* visitor) const;

  // startViewTransition() of `element`, or of a document whose document element
  // it is, or null. `update` is empty for no callback.
  static ViewTransition* Start(Element* element,
                               v8::Local<v8::Function> update,
                               const std::vector<std::u16string>& types);
  // activeViewTransition.
  static ViewTransition* ActiveOf(const Document& document);
  static ViewTransition* ActiveOf(const Element& element);

  // ViewTransitionUtils::GetTransition(): the one of `element` that goes on, or
  // null. The document's is that of the document element.
  static ViewTransitionRun* RunOf(const Element& element);
  // TransitionForParticipant(): one that `element`, which is not the document
  // element, takes part in, or null.
  ViewTransitionRun* RunOfParticipant(const Element& element) const;

  // Those that take part in the document's transition, but for the document
  // element.
  HeapValueVector<cppgc::Member<Element>> DocumentParticipants() const;

  void DidChangeVisibilityState();
  // Document::Shutdown(): the next document may take over the window, and with
  // it the context, whose end would else end each transition.
  void DidShutDownDocument();

  // LocalFrameView::RunViewTransitionSteps() in a frame: lays the document out
  // again if they need it, after which the frame's steps have to run once more.
  // Returns whether that is so.
  bool RunStepsInFrame();
  void WillCommitFrame();

  // What a transition says.
  void OnTransitionFinished(ViewTransitionRun& run);
  void OnSkippedWithPendingCallback(ViewTransitionRun& run);
  void OnSkippedCallbackInvoked(ViewTransitionRun& run);
  void OnCaptureCommitted(ViewTransitionRun& run);

 private:
  ViewTransition* StartTransition(Element& element,
                                  v8::Local<v8::Function> update,
                                  const std::vector<std::u16string>& types);
  // The one of `element`, which may be done.
  ViewTransitionRun* FindRun(const Element& element) const;
  // The document's, then those of elements.
  HeapValueVector<cppgc::Member<ViewTransitionRun>> AllRuns() const;
  // Whether some capture is under way that is not among `captured_`.
  bool HasActiveCaptures() const;
  void AdvanceCapturedTransitions();

  const cppgc::Member<Document> document_;
  cppgc::Member<ViewTransitionRun> document_run_;
  HeapVector<ViewTransitionRun> element_runs_;
  // Those whose callback has yet to run, one for each scope.
  HeapVector<ViewTransitionRun> skipped_with_pending_callback_;
  // All captures of a document end together.
  HeapVector<ViewTransitionRun> captured_;
};

}  // namespace mitto

#endif  // MITTO_DOM_DOCUMENT_VIEW_TRANSITIONS_H_
