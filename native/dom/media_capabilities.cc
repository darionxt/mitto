// Copyright 2017 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/media_capabilities.h"

#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_media_capabilities.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/media_key_system_access.h"
#include "mitto/dom/parsed_content_type.h"
#include "mitto/dom/script_values.h"
#include "mitto/dom/window_task.h"
#include "mitto/media/clear_key.h"
#include "mitto/media/decoding_info.h"
#include "mitto/media/platform_decoders.h"
#include "mitto/media/webrtc_info.h"
#include "mitto/page_messages.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

constexpr std::u16string_view kAudioPrefix = u"audio/";
constexpr std::u16string_view kVideoPrefix = u"video/";
constexpr std::u16string_view kApplicationPrefix = u"application/";
constexpr std::u16string_view kCodecs = u"codecs";

// The type of a configuration that is for a call, not for a file or a
// MediaSource.
constexpr std::u16string_view kWebrtc = u"webrtc";

bool IsValidFrameRate(double framerate) {
  return std::isfinite(framerate) && framerate > 0;
}

bool IsValidMimeType(const std::u16string& content_type,
                     std::u16string_view prefix,
                     bool is_webrtc) {
  const ParsedContentType parsed(content_type);
  if (!parsed.IsValid()) {
    return false;
  }
  if (!parsed.MimeType().starts_with(prefix) &&
      (is_webrtc || !parsed.MimeType().starts_with(kApplicationPrefix))) {
    return false;
  }

  // No requirement on parameters for RTP MIME types.
  if (is_webrtc) {
    return true;
  }
  const auto& parameters = parsed.GetParameters().Items();
  return parameters.empty() ||
         (parameters.size() == 1 &&
          base::EqualsCaseInsensitiveASCII(parameters.front().first, kCodecs));
}

// The members that the IDL requires are always there, although the bindings
// have them as optionals.
bool IsValidVideoConfiguration(const bindings::VideoConfiguration& video,
                               bool is_decode,
                               bool is_webrtc) {
  return IsValidMimeType(*video.content_type, kVideoPrefix, is_webrtc) &&
         IsValidFrameRate(*video.framerate) &&
         // scalabilityMode only valid for WebRTC encode configuration.
         (!video.scalability_mode || (is_webrtc && !is_decode)) &&
         // spatialScalability only valid for WebRTC decode configuration.
         (!video.spatial_scalability || (is_webrtc && is_decode));
}

// What IsValidMediaDecodingConfiguration() and its counterpart share: the
// message of the error that `configuration` makes, or an empty one.
std::string_view CheckConfiguration(
    const bindings::MediaConfiguration& configuration,
    bool is_decode,
    bool is_webrtc) {
  if (configuration.video &&
      !IsValidVideoConfiguration(*configuration.video, is_decode, is_webrtc)) {
    return "The video configuration dictionary is not valid.";
  }
  if (configuration.audio &&
      !IsValidMimeType(*configuration.audio->content_type, kAudioPrefix,
                       is_webrtc)) {
    return "The audio configuration dictionary is not valid.";
  }
  return std::string_view();
}

constexpr std::string_view kNeitherVideoNorAudio =
    "The configuration dictionary has neither |video| nor |audio| specified "
    "and needs at least one of them.";

std::string_view CheckDecodingConfiguration(
    const bindings::MediaDecodingConfiguration& configuration,
    bool is_webrtc) {
  if (!configuration.video && !configuration.audio) {
    return kNeitherVideoNorAudio;
  }
  if (configuration.key_system_configuration) {
    if (is_webrtc) {
      return "The keySystemConfiguration object cannot be set for webrtc "
             "MediaDecodingType.";
    }
    if (configuration.key_system_configuration->audio && !configuration.audio) {
      return "The keySystemConfiguration object contains an audio property but "
             "the root configuration has no audio configuration.";
    }
    if (configuration.key_system_configuration->video && !configuration.video) {
      return "The keySystemConfiguration object contains a video property but "
             "the root configuration has no video configuration.";
    }
  }
  return CheckConfiguration(configuration, /*is_decode=*/true, is_webrtc);
}

// ParseContentType(), of a type that IsValidMimeType() took.
media::StreamType GetStreamType(const std::u16string& content_type) {
  const ParsedContentType parsed(content_type);
  return {.mime_type = base::ToLowerASCII(parsed.MimeType()),
          .codec =
              parsed.ParameterValueForName(kCodecs).value_or(std::u16string())};
}

// ParseDynamicRangeConfigurations(), with the type and the size.
media::VideoStream GetVideoStream(const bindings::VideoConfiguration& video) {
  media::VideoStream stream;
  stream.type = GetStreamType(*video.content_type);
  stream.width = *video.width;
  stream.height = *video.height;
  if (video.hdr_metadata_type == u"smpteSt2086") {
    stream.hdr_metadata = media::HdrMetadataType::kSmpteSt2086;
  } else if (video.hdr_metadata_type == u"smpteSt2094-10") {
    stream.hdr_metadata = media::HdrMetadataType::kSmpteSt2094_10;
  } else if (video.hdr_metadata_type == u"smpteSt2094-40") {
    stream.hdr_metadata = media::HdrMetadataType::kSmpteSt2094_40;
  }
  if (video.color_gamut == u"srgb") {
    stream.color_space.primaries = media::VideoColorSpace::kPrimariesBT709;
  } else if (video.color_gamut == u"p3") {
    stream.color_space.primaries =
        media::VideoColorSpace::kPrimariesSMPTEST431_2;
  } else if (video.color_gamut == u"rec2020") {
    stream.color_space.primaries = media::VideoColorSpace::kPrimariesBT2020;
  }
  if (video.transfer_function == u"srgb") {
    stream.color_space.transfer = media::VideoColorSpace::kTransferBT709;
  } else if (video.transfer_function == u"pq") {
    stream.color_space.transfer = media::VideoColorSpace::kTransferSMPTEST2084;
  } else if (video.transfer_function == u"hlg") {
    stream.color_space.transfer = media::VideoColorSpace::kTransferAribStdB67;
  }
  return stream;
}

// ToSdpAudioFormat() of the configuration's sound, if it has one: the name of
// its codec, of which the answer alone depends.
std::optional<std::string> GetWebrtcAudio(
    const bindings::MediaConfiguration& configuration) {
  if (!configuration.audio) {
    return std::nullopt;
  }
  return base::UTF16ToUTF8(ParsedContentType(*configuration.audio->content_type)
                               .MimeType()
                               .substr(kAudioPrefix.size()));
}

// ToSdpVideoFormat() of its video, with the size and the frame rate.
std::optional<media::WebrtcVideo> GetWebrtcVideo(
    const bindings::MediaConfiguration& configuration) {
  if (!configuration.video) {
    return std::nullopt;
  }
  const ParsedContentType parsed(*configuration.video->content_type);
  std::map<std::string, std::string> parameters;
  for (const auto& [name, value] : parsed.GetParameters().Items()) {
    parameters[base::UTF16ToUTF8(name)] = base::UTF16ToUTF8(value);
  }
  return media::WebrtcVideo{
      .format = media::SdpVideoFormat(
          base::UTF16ToUTF8(parsed.MimeType().substr(kVideoPrefix.size())),
          std::move(parameters)),
      .width = *configuration.video->width,
      .height = *configuration.video->height,
      .framerate = *configuration.video->framerate};
}

// MediaKeySystemAccessInitializerBase::GenerateWarningAndReportMetrics(), of a
// key system that the page names, whether Chrome has it or not.
void WarnOfKeySystem(
    ExecutionContext& context,
    const bindings::MediaDecodingConfiguration& configuration) {
  const bindings::MediaCapabilitiesKeySystemConfiguration& key_system =
      *configuration.key_system_configuration;
  const std::u16string& name = *key_system.key_system;
  if (name == u"com.microsoft.playready.recommendation" ||
      name == u"com.microsoft.playready.recommendation.3000") {
    context.AddConsoleMessage(
        ConsoleLevel::kWarning,
        base::UTF16ToUTF8(name) +
            ": Internal testing is highly recommended prior to enabling "
            "PlayReady playback on Windows. Failure to do so may cause "
            "application instability or playback errors.\n\nBefore generating "
            "a request, setServerCertificate() must be called with a valid "
            "server certificate. Otherwise, generateRequest() could fail.");
  } else if (name == u"com.widevine.alpha" && configuration.video &&
             (!key_system.video || key_system.video->robustness.empty())) {
    context.AddConsoleMessage(
        ConsoleLevel::kWarning,
        "It is recommended that a robustness level be specified. Not "
        "specifying the robustness level could result in unexpected "
        "behavior.");
  }
}

enum class Method { kDecodingInfo, kWebrtcDecodingInfo, kWebrtcEncodingInfo };

// `info` as the MediaCapabilitiesDecodingInfo of the current realm, which has
// the key system's `access` too, null without one, or for encodingInfo() as its
// MediaCapabilitiesInfo.
v8::Local<v8::Object> InfoObject(v8::Isolate* isolate,
                                 const media::CapabilitiesInfo& info,
                                 Method method,
                                 MediaKeySystemAccess* access = nullptr) {
  std::vector<std::pair<std::string_view, v8::Local<v8::Value>>> members = {
      {"powerEfficient", v8::Boolean::New(isolate, info.power_efficient)},
      {"smooth", v8::Boolean::New(isolate, info.smooth)},
      {"supported", v8::Boolean::New(isolate, info.supported)}};
  if (method != Method::kWebrtcEncodingInfo) {
    members.emplace_back("keySystemAccess", bindings::ToV8(isolate, access));
  }
  return PlainObject(isolate, members);
}

// Resolves `resolver` with `info` at once, or from a task of its own where
// Chrome asks its browser first.
void ResolveWith(v8::Isolate* isolate,
                 v8::Local<v8::Promise::Resolver> resolver,
                 v8::Local<v8::Object> info,
                 bool asks_browser) {
  if (asks_browser) {
    ResolveFromTask(isolate, resolver, info);
  } else {
    std::ignore = resolver->Resolve(isolate->GetCurrentContext(), info);
  }
}

// A promise of the receiver's realm that resolves with `info`: at once, or from
// a task where Chrome asks its browser first. In a frame that has gone, a call
// is never answered, nor is what waits for that task.
v8::Local<v8::Promise> ResolvedWith(v8::Isolate* isolate,
                                    const media::CapabilitiesInfo& info,
                                    Method method) {
  const v8::Local<v8::Context> context =
      bindings::ReceiverRealmScope::CreationContext(isolate);
  const v8::Context::Scope receiver_scope(context);
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(context).ToLocal(&resolver)) {
    return v8::Local<v8::Promise>();
  }
  if (method != Method::kDecodingInfo &&
      !ExecutionContext::OfReceiver().HasContext()) {
    return resolver->GetPromise();
  }
  ResolveWith(isolate, resolver, InfoObject(isolate, info, method),
              info.asks_browser);
  return resolver->GetPromise();
}

// GetEmeSupport(): what a configuration with a key system throws before Chrome
// looks for that system. Returns whether it threw.
bool ThrowIfNoKeySystem(
    ExecutionContext& context,
    const bindings::MediaCapabilitiesKeySystemConfiguration& configuration,
    bindings::ExceptionState& exception_state) {
  if (!context.HasContext()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "The context provided is not associated with a page.");
    return true;
  }
  if (!context.AllowsEncryptedMedia()) {
    context.AddConsoleMessage(
        ConsoleLevel::kWarning,
        "Encrypted Media access has been blocked because of a Feature Policy "
        "applied to the current document. See https://crbug.com/414348233 for "
        "more details.");
    exception_state.ThrowDOMException(
        "SecurityError",
        "decodingInfo(): Creating MediaKeySystemAccess is disabled by feature "
        "policy.");
    return true;
  }
  if (!context.IsWindow()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "Encrypted Media decoding info not available in Worker context.");
    return true;
  }
  if (!context.IsSecureContext()) {
    exception_state.ThrowDOMException(
        "SecurityError",
        "Encrypted Media decoding info can only be queried in a secure "
        "context.");
    return true;
  }
  if (!configuration.key_system || configuration.key_system->empty()) {
    exception_state.ThrowTypeError("The key system String is not valid.");
    return true;
  }
  return false;
}

// What it asks of the key system for the stream of `content_type`, of which
// `track` says more. ConvertCapabilities() reads a type with more than the
// codecs parameter as one without, but no such type comes here.
media::KeySystemCapability GetCapability(
    const std::u16string& content_type,
    const std::optional<bindings::KeySystemTrackConfiguration>& track) {
  media::KeySystemCapability capability = {.content_type = content_type,
                                           .type = GetStreamType(content_type)};
  if (track) {
    capability.robustness = track->robustness;
    capability.encryption_scheme =
        track->encryption_scheme.value_or(std::nullopt);
  }
  return capability;
}

// The access to the key system of `configuration`, or null if Chrome does not
// have that system, or not for the streams.
MediaKeySystemAccess* FindKeySystem(
    const bindings::MediaDecodingConfiguration& configuration,
    const media::PlatformDecoders& decoders) {
  const bindings::MediaCapabilitiesKeySystemConfiguration& key_system =
      *configuration.key_system_configuration;
  if (key_system.key_system != media::kClearKeyKeySystem) {
    return nullptr;
  }
  media::KeySystemConfiguration candidate;
  candidate.init_data_type = key_system.init_data_type;
  candidate.distinctive_identifier = key_system.distinctive_identifier;
  candidate.persistent_state = key_system.persistent_state;
  candidate.session_types = key_system.session_types.value_or(
      std::vector<std::u16string>({u"temporary"}));
  if (configuration.audio) {
    candidate.audio =
        GetCapability(*configuration.audio->content_type, key_system.audio);
  }
  if (configuration.video) {
    candidate.video =
        GetCapability(*configuration.video->content_type, key_system.video);
  }
  std::optional<media::KeySystemConfiguration> selected =
      media::SelectClearKeyConfiguration(candidate, decoders);
  return selected ? MediaKeySystemAccess::Create(*key_system.key_system,
                                                 *std::move(selected))
                  : nullptr;
}

}  // namespace

struct MediaCapabilities::WaitingAnswers {
  struct Answer {
    v8::Global<v8::Promise::Resolver> resolver;
    v8::Global<v8::Object> info;
    bool asks_browser = false;
  };

  // WebEncryptedMediaClientImpl::OnKeySystemsUpdated(), in the frame's context.
  // Resolving may run a page's script, as a getter that it gave
  // Object.prototype for "then". A question from there is answered at once, and
  // once it has removed the frame, the others stay as they are.
  static void Resolve(std::unique_ptr<WaitingAnswers> waiting) {
    const std::vector<Answer> answers = std::move(waiting->answers);
    waiting.reset();
    v8::Isolate* const isolate = v8::Isolate::GetCurrent();
    const ExecutionContext& context = ExecutionContext::Current();
    for (const Answer& answer : answers) {
      if (!context.HasContext()) {
        return;
      }
      const v8::HandleScope handle_scope(isolate);
      ResolveWith(isolate, answer.resolver.Get(isolate),
                  answer.info.Get(isolate), answer.asks_browser);
    }
  }

  // In the order of their questions.
  std::vector<Answer> answers;
  base::WeakPtrFactory<WaitingAnswers> weak_factory{this};
};

// static
MediaCapabilities* MediaCapabilities::Create() {
  return bindings::MakeGarbageCollected<MediaCapabilities>();
}

MediaCapabilities::MediaCapabilities() = default;
MediaCapabilities::~MediaCapabilities() = default;

const bindings::WrapperTypeInfo* MediaCapabilities::GetWrapperTypeInfo() const {
  return &bindings::V8MediaCapabilities::kWrapperTypeInfo;
}

v8::Local<v8::Promise> MediaCapabilities::DecodingInfo(
    const bindings::MediaDecodingConfiguration& configuration,
    bindings::ExceptionState& exception_state) {
  v8::Isolate* const isolate = exception_state.GetIsolate();
  const bool is_webrtc = configuration.type == kWebrtc;
  if (const std::string_view message =
          CheckDecodingConfiguration(configuration, is_webrtc);
      !message.empty()) {
    exception_state.ThrowTypeError(message);
    return v8::Local<v8::Promise>();
  }

  ExecutionContext& context = ExecutionContext::OfReceiver();
  const media::PlatformDecoders decoders =
      media::PlatformDecoders::Of(context.Start());
  if (is_webrtc) {
    return ResolvedWith(
        isolate,
        media::GetWebrtcDecodingInfo(
            GetWebrtcAudio(configuration), GetWebrtcVideo(configuration),
            configuration.video &&
                configuration.video->spatial_scalability.value_or(false),
            decoders),
        Method::kWebrtcDecodingInfo);
  }

  media::DecodingQuery query;
  query.is_media_source = configuration.type == u"media-source";
  query.is_encrypted = configuration.key_system_configuration.has_value();
  if (configuration.audio) {
    query.audio = GetStreamType(*configuration.audio->content_type);
  }
  if (configuration.video) {
    query.video = GetVideoStream(*configuration.video);
  }
  std::string console_warning;
  if (!media::CanDecode(query, decoders, console_warning)) {
    // A window of no frame has no console.
    if (!console_warning.empty() && context.HasContext()) {
      context.AddConsoleMessage(ConsoleLevel::kWarning,
                                std::move(console_warning));
    }
    return ResolvedWith(isolate, media::CapabilitiesInfo(),
                        Method::kDecodingInfo);
  }
  if (configuration.key_system_configuration) {
    if (ThrowIfNoKeySystem(context, *configuration.key_system_configuration,
                           exception_state)) {
      return v8::Local<v8::Promise>();
    }
    WarnOfKeySystem(context, configuration);
    MediaKeySystemAccess* const access = FindKeySystem(configuration, decoders);
    return AnswerOfKeySystem(
        isolate,
        access ? media::GetDecodingInfo(query, decoders,
                                        /*asks_gpu=*/context.IsWindow())
               : media::CapabilitiesInfo(),
        access);
  }
  return ResolvedWith(isolate,
                      media::GetDecodingInfo(query, decoders,
                                             /*asks_gpu=*/context.IsWindow()),
                      Method::kDecodingInfo);
}

v8::Local<v8::Promise> MediaCapabilities::AnswerOfKeySystem(
    v8::Isolate* isolate,
    const media::CapabilitiesInfo& info,
    MediaKeySystemAccess* access) {
  const v8::Local<v8::Context> context =
      bindings::ReceiverRealmScope::CreationContext(isolate);
  const v8::Context::Scope receiver_scope(context);
  v8::Local<v8::Promise::Resolver> resolver;
  if (!v8::Promise::Resolver::New(context).ToLocal(&resolver)) {
    return v8::Local<v8::Promise>();
  }
  const v8::Local<v8::Object> value =
      InfoObject(isolate, info, Method::kDecodingInfo, access);
  if (!asked_for_key_systems_) {
    asked_for_key_systems_ = true;
    auto waiting = std::make_unique<WaitingAnswers>();
    waiting_answers_ = waiting->weak_factory.GetWeakPtr();
    PostTaskInContext(
        &ExecutionContext::OfReceiver(), TaskType::kMiscPlatformAPI,
        base::BindOnce(&WaitingAnswers::Resolve, std::move(waiting)));
  }
  if (waiting_answers_) {
    waiting_answers_->answers.push_back(
        {.resolver = v8::Global<v8::Promise::Resolver>(isolate, resolver),
         .info = v8::Global<v8::Object>(isolate, value),
         .asks_browser = info.asks_browser});
  } else {
    ResolveWith(isolate, resolver, value, info.asks_browser);
  }
  return resolver->GetPromise();
}

v8::Local<v8::Promise> MediaCapabilities::EncodingInfo(
    const bindings::MediaEncodingConfiguration& configuration,
    bindings::ExceptionState& exception_state) {
  // MediaCapabilitiesEncodingInfo is off, so "record" is refused as if it were
  // no value of the enumeration.
  if (configuration.type != kWebrtc) {
    exception_state.ThrowTypeError(
        "The provided value 'record' is not a valid enum value of type "
        "MediaEncodingType.");
    return v8::Local<v8::Promise>();
  }
  const std::string_view message =
      configuration.video || configuration.audio
          ? CheckConfiguration(configuration, /*is_decode=*/false,
                               /*is_webrtc=*/true)
          : kNeitherVideoNorAudio;
  if (!message.empty()) {
    exception_state.ThrowTypeError(message);
    return v8::Local<v8::Promise>();
  }

  std::optional<std::string> scalability_mode;
  if (configuration.video && configuration.video->scalability_mode) {
    scalability_mode =
        base::UTF16ToUTF8(*configuration.video->scalability_mode);
  }
  return ResolvedWith(exception_state.GetIsolate(),
                      media::GetWebrtcEncodingInfo(
                          GetWebrtcAudio(configuration),
                          GetWebrtcVideo(configuration), scalability_mode),
                      Method::kWebrtcEncodingInfo);
}

}  // namespace mitto
