// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// WebRTC's RTCRtpSender and RTCRtpReceiver, whose static getCapabilities() says
// what a call could carry. No page has an object of either yet, as
// RTCPeerConnection is a Known Gap.
//
// Upstream: third_party/blink/renderer/modules/peerconnection/rtc_rtp_sender.cc
// Upstream: third_party/blink/renderer/modules/peerconnection/rtc_rtp_receiver.cc

#ifndef MITTO_DOM_RTC_RTP_CAPABILITIES_H_
#define MITTO_DOM_RTC_RTP_CAPABILITIES_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

class RTCRtpSender final : public bindings::ScriptWrappable {
 public:
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  RTCRtpSender();
  ~RTCRtpSender() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // A new RTCRtpCapabilities each call, or an empty handle for null, which a
  // kind other than "audio" and "video" gives.
  static v8::Local<v8::Object> GetCapabilities(const std::u16string& kind);
};

class RTCRtpReceiver final : public bindings::ScriptWrappable {
 public:
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  RTCRtpReceiver();
  ~RTCRtpReceiver() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // As RTCRtpSender's.
  static v8::Local<v8::Object> GetCapabilities(const std::u16string& kind);
};

}  // namespace mitto

#endif  // MITTO_DOM_RTC_RTP_CAPABILITIES_H_
