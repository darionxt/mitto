// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/frame/post_layout_snapshot_client.h

#ifndef MITTO_DOM_POST_LAYOUT_SNAPSHOT_CLIENT_H_
#define MITTO_DOM_POST_LAYOUT_SNAPSHOT_CLIENT_H_

#include "v8/include/cppgc/garbage-collected.h"

namespace mitto {

// What goes by a state of the boxes, such as how far something is scrolled, as
// each frame finds it after its layout and again after a ResizeObserver ran,
// and keeps that until the next frame, however often a script has the boxes
// laid out in between. Its document knows it from
// Document::AddPostLayoutSnapshotClient() on.
class PostLayoutSnapshotClient : public cppgc::GarbageCollectedMixin {
 public:
  // A frame's style and layout are done. Returns whether the state of the last
  // frame no longer holds, so that both have to run again.
  virtual bool UpdateSnapshot() = 0;

  // At the end of a frame: whether the state is another one by now, for which
  // there is to be a next frame.
  virtual bool ShouldScheduleNextService() const = 0;
};

}  // namespace mitto

#endif  // MITTO_DOM_POST_LAYOUT_SNAPSHOT_CLIENT_H_
