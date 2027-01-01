// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/media_recorder.h"

#include "mitto/bindings/v8_media_recorder.h"
#include "mitto/media/type_checks.h"

namespace mitto {

// static
MediaRecorder* MediaRecorder::Create() {
  return bindings::MakeGarbageCollected<MediaRecorder>();
}

// static
bindings::ScriptWrappable* MediaRecorder::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<MediaRecorder>(
      info, bindings::V8MediaRecorder::kWrapperTypeInfo);
}

MediaRecorder::MediaRecorder() = default;
MediaRecorder::~MediaRecorder() = default;

const bindings::WrapperTypeInfo* MediaRecorder::GetWrapperTypeInfo() const {
  return &bindings::V8MediaRecorder::kWrapperTypeInfo;
}

// static
bool MediaRecorder::IsTypeSupported(const std::u16string& type) {
  return media::MediaRecorderSupportsType(type);
}

}  // namespace mitto
