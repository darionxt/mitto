// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/rtc_rtp_capabilities.h"

#include <string_view>
#include <utility>
#include <vector>

#include "mitto/bindings/known_gap.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_rtc_rtp_receiver.h"
#include "mitto/bindings/v8_rtc_rtp_sender.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/script_values.h"
#include "mitto/media/platform_decoders.h"
#include "mitto/media/webrtc_capabilities.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

v8::Local<v8::Object> CodecObject(v8::Isolate* isolate,
                                  const media::RtpCodec& codec) {
  std::vector<std::pair<std::string_view, v8::Local<v8::Value>>> members;
  if (codec.channels) {
    members.emplace_back("channels", v8::Integer::New(isolate, codec.channels));
  }
  members.emplace_back("clockRate",
                       v8::Integer::New(isolate, codec.clock_rate));
  members.emplace_back("mimeType",
                       bindings::ToV8ByteString(isolate, codec.mime_type));
  if (!codec.sdp_fmtp_line.empty()) {
    members.emplace_back(
        "sdpFmtpLine", bindings::ToV8ByteString(isolate, codec.sdp_fmtp_line));
  }
  return PlainObject(isolate, members);
}

v8::Local<v8::Object> CapabilitiesOf(const std::u16string& kind,
                                     media::RtpDirection direction) {
  const ExecutionContext& context = ExecutionContext::Current();
  if (!context.HasContext() || (kind != u"audio" && kind != u"video")) {
    return v8::Local<v8::Object>();
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const media::RtpKind rtp_kind =
      kind == u"audio" ? media::RtpKind::kAudio : media::RtpKind::kVideo;

  std::vector<v8::Local<v8::Value>> codecs;
  for (const media::RtpCodec& codec : media::GetRtpCodecs(
           rtp_kind, direction, media::PlatformDecoders::Of(context.Start()))) {
    codecs.push_back(CodecObject(isolate, codec));
  }
  std::vector<v8::Local<v8::Value>> extensions;
  for (const std::string_view uri : media::GetRtpHeaderExtensions(rtp_kind)) {
    extensions.push_back(PlainObject(
        isolate, {{"direction", bindings::ToV8String(isolate, u"sendrecv")},
                  {"uri", bindings::ToV8ByteString(isolate, uri)}}));
  }
  return PlainObject(
      isolate,
      {{"codecs", v8::Array::New(isolate, codecs.data(), codecs.size())},
       {"headerExtensions",
        v8::Array::New(isolate, extensions.data(), extensions.size())}});
}

}  // namespace

// static
bindings::ScriptWrappable* RTCRtpSender::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<RTCRtpSender>(
      info, bindings::V8RTCRtpSender::kWrapperTypeInfo);
}

RTCRtpSender::RTCRtpSender() = default;
RTCRtpSender::~RTCRtpSender() = default;

const bindings::WrapperTypeInfo* RTCRtpSender::GetWrapperTypeInfo() const {
  return &bindings::V8RTCRtpSender::kWrapperTypeInfo;
}

// static
v8::Local<v8::Object> RTCRtpSender::GetCapabilities(
    const std::u16string& kind) {
  return CapabilitiesOf(kind, media::RtpDirection::kSend);
}

// static
bindings::ScriptWrappable* RTCRtpReceiver::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<RTCRtpReceiver>(
      info, bindings::V8RTCRtpReceiver::kWrapperTypeInfo);
}

RTCRtpReceiver::RTCRtpReceiver() = default;
RTCRtpReceiver::~RTCRtpReceiver() = default;

const bindings::WrapperTypeInfo* RTCRtpReceiver::GetWrapperTypeInfo() const {
  return &bindings::V8RTCRtpReceiver::kWrapperTypeInfo;
}

// static
v8::Local<v8::Object> RTCRtpReceiver::GetCapabilities(
    const std::u16string& kind) {
  return CapabilitiesOf(kind, media::RtpDirection::kReceive);
}

}  // namespace mitto
