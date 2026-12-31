// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Why a view transition does not animate, and what its promises say of it.
//
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_skip_reason.cc
// Upstream: third_party/blink/renderer/core/view_transition/view_transition_skip_reason.h

#ifndef MITTO_DOM_VIEW_TRANSITION_SKIP_REASON_H_
#define MITTO_DOM_VIEW_TRANSITION_SKIP_REASON_H_

#include <string_view>

namespace mitto {

// Those of Blink's that a transition within a document can have.
enum class ViewTransitionSkipReason {
  kUserSkipped,
  kNewTransitionStarted,
  kDocumentHidden,
  kNoView,
  kTimeout,
  kUnsupportedCapture,
  kCaptureFailed,
  kStartFailed,
  kSnapshotRootChangedSize,
  kContextDestroyed,
  kIncompatibleStyle,
  kPostPrePaintFailed,
};

// The DOMException that `ready` rejects with, as Blink's
// ViewTransition::PromiseResponse has them besides kResolve.
enum class ViewTransitionRejection {
  kAbort,
  kInvalidState,
  kTimeout,
};

std::string_view SkipReasonToString(ViewTransitionSkipReason reason);

}  // namespace mitto

#endif  // MITTO_DOM_VIEW_TRANSITION_SKIP_REASON_H_
