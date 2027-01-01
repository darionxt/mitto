// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The MediaStream Recording API's MediaRecorder: what a page reads of it
// without making one, its static isTypeSupported(). Its constructor and other
// members are Known Gaps.
//
// Upstream: third_party/blink/renderer/modules/mediarecorder/media_recorder.cc

#ifndef MITTO_DOM_MEDIA_RECORDER_H_
#define MITTO_DOM_MEDIA_RECORDER_H_

#include <string>

#include "mitto/dom/event_target.h"

namespace mitto {

class MediaRecorder final : public EventTarget {
 public:
  static MediaRecorder* Create();
  // The one a Known Gap gives, whose wrapper is of `info`.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  MediaRecorder();
  ~MediaRecorder() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  static bool IsTypeSupported(const std::u16string& type);
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_RECORDER_H_
