// Copyright 2017 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Media Capabilities API's MediaCapabilities, navigator.mediaCapabilities:
// whether Chrome on the Machine plays a video and a sound from a file, through
// a MediaSource or in a call, whether it sends them in a call, and how smoothly
// and at what cost. A configuration with a key system is checked as Chrome
// checks it, and then finds none, a Known Gap.
//
// Upstream: third_party/blink/renderer/modules/encryptedmedia/encrypted_media_utils.h
// Upstream: third_party/blink/renderer/modules/media_capabilities/media_capabilities.cc
// Upstream: third_party/blink/renderer/modules/encryptedmedia/media_key_system_access_initializer_base.cc
// Upstream: third_party/blink/renderer/platform/peerconnection/webrtc_util.cc
// Upstream: media/base/key_systems_impl.cc

#ifndef MITTO_DOM_MEDIA_CAPABILITIES_H_
#define MITTO_DOM_MEDIA_CAPABILITIES_H_

#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace bindings {
struct MediaDecodingConfiguration;
struct MediaEncodingConfiguration;
}  // namespace bindings

class MediaCapabilities final : public bindings::ScriptWrappable {
 public:
  static MediaCapabilities* Create();

  MediaCapabilities();
  ~MediaCapabilities() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  v8::Local<v8::Promise> DecodingInfo(
      const bindings::MediaDecodingConfiguration& configuration,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Promise> EncodingInfo(
      const bindings::MediaEncodingConfiguration& configuration,
      bindings::ExceptionState& exception_state);

 private:
  // KeySystemsImpl::UpdateIfNeeded(): whether a question for a key system waits
  // for the browser, which the first one of a frame has Chrome ask what key
  // systems there are. Those before its answer, in a task, wait with it.
  bool WaitsForKeySystems();

  bool asked_for_key_systems_ = false;
  bool has_key_systems_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_CAPABILITIES_H_
