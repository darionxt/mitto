// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/media_source.h"

#include "mitto/bindings/v8_media_source.h"
#include "mitto/dom/execution_context.h"
#include "mitto/media/platform_decoders.h"
#include "mitto/media/type_checks.h"

namespace mitto {

// static
MediaSource* MediaSource::Create() {
  return bindings::MakeGarbageCollected<MediaSource>();
}

// static
bindings::ScriptWrappable* MediaSource::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<MediaSource>(
      info, bindings::V8MediaSource::kWrapperTypeInfo);
}

MediaSource::MediaSource() = default;
MediaSource::~MediaSource() = default;

const bindings::WrapperTypeInfo* MediaSource::GetWrapperTypeInfo() const {
  return &bindings::V8MediaSource::kWrapperTypeInfo;
}

// static
bool MediaSource::IsTypeSupported(const std::u16string& type) {
  return media::MediaSourceSupportsType(
      type, media::PlatformDecoders::Of(ExecutionContext::Current().Start()));
}

}  // namespace mitto
