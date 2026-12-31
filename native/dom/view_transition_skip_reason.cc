// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/view_transition_skip_reason.h"

#include "base/notreached.h"

namespace mitto {

std::string_view SkipReasonToString(ViewTransitionSkipReason reason) {
  switch (reason) {
    case ViewTransitionSkipReason::kUserSkipped:
      return "skipTransition() called";
    case ViewTransitionSkipReason::kNewTransitionStarted:
      return "New ViewTransition started";
    case ViewTransitionSkipReason::kDocumentHidden:
      return "Document hidden";
    case ViewTransitionSkipReason::kNoView:
      return "Document attached view missing";
    case ViewTransitionSkipReason::kTimeout:
      return "DOM update timed out";
    case ViewTransitionSkipReason::kUnsupportedCapture:
      return "Unsupported layout or style";
    case ViewTransitionSkipReason::kCaptureFailed:
      return "Snapshot capture failed";
    case ViewTransitionSkipReason::kStartFailed:
      return "Animation start failed";
    case ViewTransitionSkipReason::kSnapshotRootChangedSize:
      return "Viewport size changed";
    case ViewTransitionSkipReason::kContextDestroyed:
      return "Document destroyed";
    case ViewTransitionSkipReason::kIncompatibleStyle:
      return "Incompatible style on scope element";
    case ViewTransitionSkipReason::kPostPrePaintFailed:
      return "Prepaint layout check failed";
  }
  NOTREACHED();
}

}  // namespace mitto
