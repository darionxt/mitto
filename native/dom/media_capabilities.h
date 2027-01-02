// Copyright 2017 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2014 The Chromium Authors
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
// Upstream: third_party/blink/renderer/platform/media/web_encrypted_media_client_impl.cc
// Upstream: media/base/key_systems_impl.cc

#ifndef MITTO_DOM_MEDIA_CAPABILITIES_H_
#define MITTO_DOM_MEDIA_CAPABILITIES_H_

#include "base/memory/weak_ptr.h"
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
  struct WaitingAnswers;

  // GetEmeSupport()'s answer for a key system that Chrome does not have. A
  // frame's first question for one has Chrome ask its browser which there are,
  // as KeySystemsImpl::UpdateIfNeeded() does. It waits for that, and so do the
  // others that come before, which are all answered in one task.
  v8::Local<v8::Promise> AnswerWithoutKeySystem(v8::Isolate* isolate);

  bool asked_for_key_systems_ = false;
  // Those that wait, which the task holds: null before it is posted and once it
  // has run.
  base::WeakPtr<WaitingAnswers> waiting_answers_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_CAPABILITIES_H_
