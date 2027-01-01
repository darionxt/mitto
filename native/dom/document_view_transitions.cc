// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
//           (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2008, 2009 Torch Mobile Inc. All rights reserved.
// (http://www.torchmobile.com/)
// Copyright (C) 2008, 2009, 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) Research In Motion Limited 2010-2011. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/dom/document_view_transitions.h"

#include <algorithm>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/view_transition.h"
#include "mitto/dom/view_transition_run.h"
#include "mitto/dom/view_transition_skip_reason.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

namespace mitto {

namespace {

bool Contains(const HeapVector<ViewTransitionRun>& runs,
              const ViewTransitionRun& run) {
  for (size_t i = 0; i < runs.size(); ++i) {
    if (runs[i] == &run) {
      return true;
    }
  }
  return false;
}

void Remove(HeapVector<ViewTransitionRun>& runs, const ViewTransitionRun& run) {
  runs.EraseIf(
      [&run](const ViewTransitionRun* other) { return other == &run; });
}

ViewTransition* ScriptObjectOf(const ViewTransitionRun* run) {
  return run ? &run->GetScriptObject() : nullptr;
}

}  // namespace

DocumentViewTransitions::DocumentViewTransitions(Document& document)
    : document_(&document) {}

DocumentViewTransitions::~DocumentViewTransitions() = default;

void DocumentViewTransitions::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(document_run_);
  visitor->Trace(element_runs_);
  visitor->Trace(skipped_with_pending_callback_);
  visitor->Trace(captured_);
}

// static
ViewTransition* DocumentViewTransitions::Start(
    Element* element,
    v8::Local<v8::Function> update,
    const std::vector<std::u16string>& types) {
  return element
             ? element->GetDocument().EnsureViewTransitions().StartTransition(
                   *element, update, types)
             : nullptr;
}

// static
ViewTransition* DocumentViewTransitions::ActiveOf(const Document& document) {
  const DocumentViewTransitions* const transitions =
      document.GetViewTransitions();
  return transitions ? ScriptObjectOf(transitions->document_run_) : nullptr;
}

// static
ViewTransition* DocumentViewTransitions::ActiveOf(const Element& element) {
  return ScriptObjectOf(RunOf(element));
}

// static
ViewTransitionRun* DocumentViewTransitions::RunOf(const Element& element) {
  const DocumentViewTransitions* const transitions =
      element.GetDocument().GetViewTransitions();
  ViewTransitionRun* const run =
      transitions ? transitions->FindRun(element) : nullptr;
  return run && !run->IsDone() ? run : nullptr;
}

ViewTransitionRun* DocumentViewTransitions::RunOfParticipant(
    const Element& element) const {
  if (document_run_ && document_run_->HasParticipant(element)) {
    return document_run_;
  }
  for (size_t i = 0; i < element_runs_.size(); ++i) {
    if (element_runs_[i]->HasParticipant(element)) {
      return element_runs_[i];
    }
  }
  return nullptr;
}

HeapValueVector<cppgc::Member<Element>>
DocumentViewTransitions::DocumentParticipants() const {
  return document_run_ ? document_run_->TransitioningElements()
                       : HeapValueVector<cppgc::Member<Element>>();
}

ViewTransition* DocumentViewTransitions::StartTransition(
    Element& element,
    v8::Local<v8::Function> update,
    const std::vector<std::u16string>& types) {
  ViewTransitionRun* previously_active = FindRun(element);
  if (previously_active) {
    // The callbacks of those that waited for its capture run in there, and may
    // start another one of the element.
    for (ViewTransitionRun* run = previously_active; run;
         run = FindRun(element)) {
      previously_active = run;
      run->SkipTransition(ViewTransitionRejection::kAbort,
                          ViewTransitionSkipReason::kNewTransitionStarted);
    }
  } else {
    for (size_t i = 0; i < skipped_with_pending_callback_.size(); ++i) {
      if (skipped_with_pending_callback_[i]->Scope() == &element) {
        previously_active = skipped_with_pending_callback_[i];
      }
    }
  }

  const bool has_view = document_->GetFrame() && document_->DefaultView();
  if (!element.IsConnected() || !has_view) {
    auto* const skipped = bindings::MakeGarbageCollected<ViewTransitionRun>(
        element, update, types, /*transitions=*/nullptr);
    skipped->SkipTransition(ViewTransitionRejection::kInvalidState,
                            ViewTransitionSkipReason::kUnsupportedCapture);
    return ScriptObjectOf(skipped);
  }

  auto* const run = bindings::MakeGarbageCollected<ViewTransitionRun>(
      element, update, types, this);
  if (run->HasDocumentScope()) {
    document_run_ = run;
  } else {
    element_runs_.push_back(run);
  }
  run->Start(previously_active);
  if (document_->Hidden()) {
    run->SkipTransition(ViewTransitionRejection::kInvalidState,
                        ViewTransitionSkipReason::kDocumentHidden);
  }
  return ScriptObjectOf(run);
}

void DocumentViewTransitions::DidChangeVisibilityState() {
  if (document_->Hidden() && document_run_) {
    document_run_->SkipTransition(ViewTransitionRejection::kInvalidState,
                                  ViewTransitionSkipReason::kDocumentHidden);
  }
}

void DocumentViewTransitions::DidShutDownDocument() {
  // The end of one capture calls the callbacks of those that wait for it, which
  // is no time for script. Each is called from a task instead, as one that is
  // skipped.
  captured_.clear();
  for (const cppgc::Member<ViewTransitionRun>& run : AllRuns()) {
    run->SkipTransition(ViewTransitionRejection::kAbort,
                        ViewTransitionSkipReason::kContextDestroyed);
  }
}

void DocumentViewTransitions::ReceiveOverdueCaptureRects(base::TimeTicks now) {
  for (const cppgc::Member<ViewTransitionRun>& run : AllRuns()) {
    if (run->HasOverdueCaptureRects(now)) {
      run->OnCaptureRectsReceived();
      v8::MicrotasksScope::PerformCheckpoint(v8::Isolate::GetCurrent());
    }
  }
}

bool DocumentViewTransitions::RunStepsInFrame() {
  for (const cppgc::Member<ViewTransitionRun>& run : AllRuns()) {
    run->RunStepsInFrame();
    if (!document_->NeedsStyleOrLayoutUpdate()) {
      continue;
    }
    // The rest goes by new boxes, which the next round of Blink's makes in any
    // case, but one here only for a document that has asked. One in a frame
    // without a box has none and stays as it is.
    document_->UpdateStyleAndLayout();
    if (!document_->NeedsStyleOrLayoutUpdate()) {
      return true;
    }
  }
  return false;
}

void DocumentViewTransitions::WillCommitFrame() {
  for (const cppgc::Member<ViewTransitionRun>& run : AllRuns()) {
    run->WillCommitFrame();
  }
}

void DocumentViewTransitions::OnTransitionFinished(ViewTransitionRun& run) {
  Remove(captured_, run);
  if (document_run_ == &run) {
    document_run_ = nullptr;
  } else {
    Remove(element_runs_, run);
  }
  if (!captured_.empty() && !HasActiveCaptures()) {
    AdvanceCapturedTransitions();
  }
}

void DocumentViewTransitions::OnSkippedWithPendingCallback(
    ViewTransitionRun& run) {
  // Blink's map keeps the first one of a scope.
  for (size_t i = 0; i < skipped_with_pending_callback_.size(); ++i) {
    if (skipped_with_pending_callback_[i]->Scope() == run.Scope()) {
      return;
    }
  }
  if (run.Scope()) {
    skipped_with_pending_callback_.push_back(&run);
  }
}

void DocumentViewTransitions::OnSkippedCallbackInvoked(ViewTransitionRun& run) {
  skipped_with_pending_callback_.EraseIf(
      [&run](const ViewTransitionRun* other) {
        return other->Scope() == run.Scope();
      });
}

void DocumentViewTransitions::OnCaptureCommitted(ViewTransitionRun& run) {
  if (!run.IsCapturing()) {
    return;
  }
  captured_.push_back(&run);
  if (!HasActiveCaptures()) {
    AdvanceCapturedTransitions();
  }
}

ViewTransitionRun* DocumentViewTransitions::FindRun(
    const Element& element) const {
  if (document_->DocumentElement() == &element) {
    return document_run_;
  }
  for (size_t i = 0; i < element_runs_.size(); ++i) {
    if (element_runs_[i]->Scope() == &element) {
      return element_runs_[i];
    }
  }
  return nullptr;
}

HeapValueVector<cppgc::Member<ViewTransitionRun>>
DocumentViewTransitions::AllRuns() const {
  HeapValueVector<cppgc::Member<ViewTransitionRun>> runs;
  if (document_run_) {
    runs.push_back(document_run_);
  }
  for (size_t i = 0; i < element_runs_.size(); ++i) {
    runs.push_back(element_runs_[i]);
  }
  return runs;
}

bool DocumentViewTransitions::HasActiveCaptures() const {
  for (const cppgc::Member<ViewTransitionRun>& run : AllRuns()) {
    if (run->IsCapturing() && !Contains(captured_, *run)) {
      return true;
    }
  }
  return false;
}

void DocumentViewTransitions::AdvanceCapturedTransitions() {
  // The callbacks can start others.
  HeapValueVector<cppgc::Member<ViewTransitionRun>> captured =
      captured_.ToVector();
  captured_.clear();
  std::ranges::sort(captured,
                    [](const cppgc::Member<ViewTransitionRun>& left,
                       const cppgc::Member<ViewTransitionRun>& right) {
                      return left->Id() < right->Id();
                    });
  for (const cppgc::Member<ViewTransitionRun>& run : captured) {
    run->OnCaptureCommitted();
  }
}

}  // namespace mitto
