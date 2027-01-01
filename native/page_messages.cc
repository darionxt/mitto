// Copyright 2011 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/page_messages.h"

#include <inttypes.h>

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

#include "base/bit_cast.h"
#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "base/numerics/byte_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"
#include "base/strings/stringprintf.h"
#include "base/values.h"
#include "mitto/header_rules.h"
#include "mitto/message_coding.h"
#include "mitto/page_protocol_version.h"
#include "url/gurl.h"

namespace mitto {
namespace {

constexpr std::string_view kTimeZoneKey = "time_zone";
constexpr std::string_view kLocaleKey = "locale";
constexpr std::string_view kWindowStateKey = "window_state";
constexpr std::string_view kContrastThemeKey = "contrast_theme";
constexpr std::string_view kInvertedColorsKey = "inverted_colors";
constexpr std::string_view kMemoryKey = "memory";
constexpr std::string_view kScaleKey = "scale";
constexpr std::string_view kNavigatorKey = "navigator";
constexpr std::string_view kConnectionKey = "connection";
// The flags of kMixedContentFound.
constexpr uint8_t kMixedContentAllowed = 1;
constexpr uint8_t kMixedContentHadRedirect = 2;
constexpr uint8_t kMixedContentFlags =
    kMixedContentAllowed | kMixedContentHadRedirect;
constexpr std::string_view kFeaturesKey = "features";
constexpr std::string_view kMediaDevicesKey = "media_devices";
// Present, and true, only for a Session that allows pop-ups.
constexpr std::string_view kAllowPopupsKey = "allow_popups";
constexpr std::string_view kWindowsFontsKey = "windows_fonts";
constexpr std::string_view kAudioInputKey = "audio_input";
constexpr std::string_view kVideoInputKey = "video_input";
constexpr std::string_view kAudioOutputKey = "audio_output";
constexpr std::string_view kGpuKey = "gpu";
constexpr std::string_view kVendorKey = "vendor";
constexpr std::string_view kRendererKey = "renderer";
constexpr std::string_view kMaxVertexUniformVectorsKey =
    "max_vertex_uniform_vectors";
constexpr std::string_view kMaxSamplesKey = "max_samples";
constexpr std::string_view kVideoFormatsKey = "video_formats";
constexpr std::string_view kEnableBlinkFeaturesKey = "enable_blink_features";
constexpr std::string_view kDisableBlinkFeaturesKey = "disable_blink_features";
constexpr std::string_view kV8FlagsKey = "v8_flags";
constexpr std::string_view kDeprecatedUnloadKey = "deprecated_unload";
constexpr std::string_view kEnabledKey = "enabled";
constexpr std::string_view kAllowListKey = "allow_list";
constexpr std::string_view kByBucketKey = "by_bucket";
constexpr std::string_view kPercentKey = "percent";
constexpr std::string_view kBucketKey = "bucket";

constexpr std::string_view kMaximised = "maximised";
constexpr std::string_view kNormal = "normal";
constexpr std::string_view kNotInverted = "none";
constexpr std::string_view kInverted = "inverted";

// Windows' contrast themes, those of Windows 11 and then those of Windows 10,
// after "none".
constexpr auto kContrastThemes = std::to_array<std::string_view>(
    {"none", "aquatic", "desert", "dusk", "night-sky", "high-contrast-1",
     "high-contrast-2", "high-contrast-black", "high-contrast-white"});

// The settings of a start that take one of a few values, each a field of
// PageStart, with the values it takes.
struct StartSetting {
  std::string_view key;
  std::string PageStart::* field;
  std::vector<std::string_view> values;
};
const std::vector<StartSetting>& StartSettings() {
  static const base::NoDestructor<std::vector<StartSetting>> settings(
      std::vector<StartSetting>{
          {"color_scheme", &PageStart::color_scheme, {"light", "dark"}},
          {"reduced_motion",
           &PageStart::reduced_motion,
           {"no-preference", "reduce"}},
          {"reduced_transparency",
           &PageStart::reduced_transparency,
           {"no-preference", "reduce"}},
          {"effective_type",
           &PageStart::effective_type,
           {"slow-2g", "2g", "3g", "4g"}},
      });
  return *settings;
}

// What Chrome on a desktop gives for the memory, in GiB.
constexpr auto kMemorySizes = std::to_array<int>({2, 4, 8, 16, 32});

// The scales of Windows' display settings run from 100% to 500%.
constexpr double kLeastScale = 1;
constexpr double kMostScale = 5;

// Names of time zones, locales and settings are short and ASCII. Which time
// zones and locales exist only the Page knows, because only it holds ICU's
// whole data.
constexpr size_t kMaxNameSize = 64;

// The texts of the navigator: a user agent and the languages of Chrome's
// setting are short in Chrome, and the other values shorter.
constexpr size_t kMaxNavigatorTextSize = 4096;
constexpr size_t kMaxUserAgentDataTextSize = 256;
constexpr size_t kMaxUserAgentDataListSize = 32;

// The names of a GPU hold what its driver calls it, in at most 127 characters,
// and a few words around it.
constexpr size_t kMaxGpuTextSize = 1024;
// WebGL 2 promises a page 256 vectors and 4 samples, and Direct3D 11 has at
// most 4096 and 32.
constexpr int kLeastVertexUniformVectors = 256;
constexpr int kMostVertexUniformVectors = 4096;
constexpr int kLeastMaxSamples = 4;
constexpr int kMostMaxSamples = 32;
// The video formats that a GPU can decode for Chrome.
constexpr auto kVideoFormats = std::to_array<std::string_view>(
    {"h264", "hevc-main", "hevc-main-10", "hevc-rext", "vp9-profile-0",
     "vp9-profile-2", "av1-main"});

// The most that a connection gives: Chrome caps the round trip at 3 seconds
// and the throughput at 10 Mbps.
constexpr uint32_t kMostRtt = 3000;
constexpr double kMostDownlink = 10;

// The names of a start, each a field of PageStart.
struct StartName {
  std::string_view key;
  std::string PageStart::* field;
};
constexpr auto kStartNames = std::to_array<StartName>({
    {kTimeZoneKey, &PageStart::time_zone},
    {kLocaleKey, &PageStart::locale},
    {kContrastThemeKey, &PageStart::contrast_theme},
});

// The numbers of a start, each a field of PageStart, and the least and the
// most that a Machine can have. Windows holds Chrome to 64 logical processors,
// in one group of them, and a Machine's display refreshes from 24 to 1000
// times a second. The limits of the sound output are Chrome's own.
// Upstream: media/base/limits.h
struct StartNumber {
  std::string_view key;
  int PageStart::* field;
  int least;
  int most;
};
constexpr int kMost = std::numeric_limits<int>::max();
constexpr int kLeast = std::numeric_limits<int>::min();
constexpr auto kStartNumbers = std::to_array<StartNumber>({
    {"processors", &PageStart::processors, 1, 64},
    {"touch_points", &PageStart::touch_points, 0, 256},
    {"work_area_x", &PageStart::work_area_x, 0, kMost},
    {"work_area_y", &PageStart::work_area_y, 0, kMost},
    {"work_area_width", &PageStart::work_area_width, 1, kMost},
    {"work_area_height", &PageStart::work_area_height, 1, kMost},
    {"window_x", &PageStart::window_x, kLeast, kMost},
    {"window_y", &PageStart::window_y, kLeast, kMost},
    {"window_width", &PageStart::window_width, 1, kMost},
    {"window_height", &PageStart::window_height, 1, kMost},
    {"screen_width", &PageStart::screen_width, 1, kMost},
    {"screen_height", &PageStart::screen_height, 1, kMost},
    {"viewport_width", &PageStart::viewport_width, 1, kMost},
    {"viewport_height", &PageStart::viewport_height, 1, kMost},
    {"refresh_rate", &PageStart::refresh_rate, 24, 1000},
    {"audio_output_sample_rate", &PageStart::audio_output_sample_rate, 3000,
     768000},
    {"audio_output_period_frames", &PageStart::audio_output_period_frames, 1,
     768000},
    {"audio_output_channels", &PageStart::audio_output_channels, 1, 32},
});

// The lists of a start's features, each a field of PageFeatures. Blink has
// about 1,300 runtime-enabled features, and gin sets a few dozen V8 flags.
struct FeatureList {
  std::string_view key;
  std::vector<std::string> PageFeatures::* field;
  size_t most;
};
constexpr auto kFeatureLists = std::to_array<FeatureList>({
    {kEnableBlinkFeaturesKey, &PageFeatures::enable_blink_features, 4096},
    {kDisableBlinkFeaturesKey, &PageFeatures::disable_blink_features, 4096},
    {kV8FlagsKey, &PageFeatures::v8_flags, 256},
});
constexpr size_t kMaxFeatureNameSize = 128;
constexpr size_t kMaxV8FlagSize = 256;
// kDeprecateUnloadByAllowList's hosts: the seed's list has a few dozen, and a
// host has at most 253 characters.
constexpr size_t kMaxAllowListSize = 4096;
constexpr size_t kMaxHostSize = 253;

constexpr uint8_t kHasResult = 0;
constexpr uint8_t kFailed = 1;

// A version of the messages, as the refusal of a hello gives it: in
// hexadecimal, as the SHA-256 that it is the start of.
std::string VersionText(uint32_t version) {
  return base::StringPrintf("0x%08" PRIx32, version);
}

std::string EncodeUint32(uint32_t value) {
  const std::array<uint8_t, 4> bytes = base::U32ToLittleEndian(value);
  return std::string(base::as_string_view(base::span(bytes)));
}

std::string EncodeUint64(uint64_t value) {
  const std::array<uint8_t, 8> bytes = base::U64ToLittleEndian(value);
  return std::string(base::as_string_view(base::span(bytes)));
}

uint32_t DecodeUint32(std::string_view bytes) {
  return base::U32FromLittleEndian(base::as_byte_span(bytes).first<4>());
}

uint64_t DecodeUint64(std::string_view bytes) {
  return base::U64FromLittleEndian(base::as_byte_span(bytes).first<8>());
}

bool IsKnown(uint32_t type) {
  return (type >= static_cast<uint32_t>(PageMessage::kHello) &&
          type <= static_cast<uint32_t>(PageMessage::kStoragePart)) ||
         (type >= static_cast<uint32_t>(PageMessage::kCacheStorage) &&
          type <= static_cast<uint32_t>(PageMessage::kIndexedDbCallback)) ||
         (type >= static_cast<uint32_t>(PageMessage::kDocumentCommitted) &&
          type <= static_cast<uint32_t>(PageMessage::kDocumentOpened)) ||
         (type >= static_cast<uint32_t>(PageMessage::kWorkerStarted) &&
          type <= static_cast<uint32_t>(PageMessage::kContextGone)) ||
         (type >= static_cast<uint32_t>(PageMessage::kRequestBodyPart) &&
          type <= static_cast<uint32_t>(PageMessage::kRequestBodyCredit)) ||
         (type >= static_cast<uint32_t>(PageMessage::kUploadProgress) &&
          type <= static_cast<uint32_t>(PageMessage::kUploadProgressTaken)) ||
         type == static_cast<uint32_t>(PageMessage::kNetworkHint) ||
         (type >= static_cast<uint32_t>(PageMessage::kStorageBuckets) &&
          type <= static_cast<uint32_t>(PageMessage::kStorageBucketsAnswer)) ||
         (type >= static_cast<uint32_t>(PageMessage::kGetFontTables) &&
          type <= static_cast<uint32_t>(PageMessage::kFontTables)) ||
         (type >= static_cast<uint32_t>(PageMessage::kInput) &&
          type <= static_cast<uint32_t>(PageMessage::kLocated)) ||
         type == static_cast<uint32_t>(PageMessage::kSendDeferredRequest) ||
         type == static_cast<uint32_t>(PageMessage::kRequestPriority) ||
         (type >=
              static_cast<uint32_t>(PageMessage::kGetLocalNetworkPermissions) &&
          type <= static_cast<uint32_t>(PageMessage::kCorsError)) ||
         (type >= static_cast<uint32_t>(PageMessage::kTraversalRequest) &&
          type <= static_cast<uint32_t>(PageMessage::kEvictDocument)) ||
         type == static_cast<uint32_t>(PageMessage::kFrameAttributes) ||
         type == static_cast<uint32_t>(PageMessage::kPermissionsPolicy) ||
         (type >= static_cast<uint32_t>(PageMessage::kIsolation) &&
          type <= static_cast<uint32_t>(PageMessage::kAgentClusterRequest)) ||
         (type >= static_cast<uint32_t>(PageMessage::kRedirect) &&
          type <= static_cast<uint32_t>(PageMessage::kMixedContentFound)) ||
         (type >= static_cast<uint32_t>(PageMessage::kWindowOpened) &&
          type <= static_cast<uint32_t>(PageMessage::kWindowClosed));
}

// The frame of a message that names `document`, which comes first.
std::string EncodeDocumentFrame(PageMessage type,
                                uint64_t document,
                                std::string_view payload) {
  return EncodeFrame(type, base::StrCat({EncodeUint64(document), payload}));
}

}  // namespace

bool IsFrameNavigationKind(PageRequestKind kind) {
  return kind == PageRequestKind::kIframe || kind == PageRequestKind::kFrame ||
         kind == PageRequestKind::kObject || kind == PageRequestKind::kEmbed;
}

bool TakesFrameCacheMode(PageRequestKind kind) {
  switch (kind) {
    case PageRequestKind::kScript:
    case PageRequestKind::kFetch:
    case PageRequestKind::kImage:
    case PageRequestKind::kStyle:
    case PageRequestKind::kFont:
    case PageRequestKind::kModule:
    case PageRequestKind::kXhr:
    case PageRequestKind::kBeacon:
    case PageRequestKind::kModuleJson:
    case PageRequestKind::kModuleCss:
    case PageRequestKind::kPrefetch:
    case PageRequestKind::kXslt:
    case PageRequestKind::kPing:
    case PageRequestKind::kObjectImage:
    case PageRequestKind::kEmbedImage:
    case PageRequestKind::kTrack:
      return true;
    case PageRequestKind::kNavigation:
    case PageRequestKind::kWorker:
    case PageRequestKind::kPaintWorklet:
    case PageRequestKind::kIframe:
    case PageRequestKind::kFrame:
    case PageRequestKind::kFavicon:
    case PageRequestKind::kEventSource:
    case PageRequestKind::kObject:
    case PageRequestKind::kEmbed:
      return false;
  }
}

namespace {

bool IsRequestKind(uint8_t kind) {
  return (kind >= static_cast<uint8_t>(PageRequestKind::kScript) &&
          kind <= static_cast<uint8_t>(PageRequestKind::kXslt)) ||
         kind == static_cast<uint8_t>(PageRequestKind::kPing) ||
         kind == static_cast<uint8_t>(PageRequestKind::kEventSource) ||
         kind == static_cast<uint8_t>(PageRequestKind::kObject) ||
         kind == static_cast<uint8_t>(PageRequestKind::kEmbed) ||
         kind == static_cast<uint8_t>(PageRequestKind::kObjectImage) ||
         kind == static_cast<uint8_t>(PageRequestKind::kEmbedImage) ||
         kind == static_cast<uint8_t>(PageRequestKind::kTrack) ||
         kind == static_cast<uint8_t>(PageRequestKind::kModuleCss) ||
         kind == static_cast<uint8_t>(PageRequestKind::kPaintWorklet);
}

// What a hyperlink's ping holds, as PingLoader::SendLinkAuditPing() makes it:
// its method, its body, its type, and how the line that says where the link
// goes starts.
constexpr std::string_view kPingMethod = "POST";
constexpr std::string_view kPingBody = "PING";
constexpr std::string_view kPingContentTypeLine = "Content-Type: text/ping\n";
constexpr std::string_view kPingToLinePrefix = "Ping-To: ";
// How the one line that an EventSource's request may have starts: the last
// event's ID, which the network service sends among the lines that CORS takes
// no notice of.
constexpr std::string_view kLastEventIdLinePrefix = "Last-Event-ID: ";
constexpr std::string_view kContentTypeLinePrefix = "Content-Type: ";

// The flags of a request, which take every bit of their byte: a new flag needs
// a byte of its own. 1 was a fetch of mode same-origin, which the mode says
// now.
constexpr uint8_t kForcePreflightFlag = 1;
constexpr uint8_t kUserActivationFlag = 2;
constexpr uint8_t kReloadFlag = 4;
constexpr uint8_t kKeepaliveFlag = 8;
constexpr uint8_t kSynchronousFlag = 16;
constexpr uint8_t kNoReferrerFlag = 32;
constexpr uint8_t kStreamsBodyFlag = 64;
constexpr uint8_t kDeferredFlag = 128;

// The bits of the byte of what a request allows of the HTTP cache, after its
// redirect mode.
constexpr uint8_t kAllowsStaleFlag = 1;
constexpr uint8_t kCacheFlags = kAllowsStaleFlag;

// The last value of each byte of a request's fixed part.
constexpr uint8_t kLastRequestMode =
    static_cast<uint8_t>(PageRequestMode::kCors);
constexpr uint8_t kLastCredentialsMode =
    static_cast<uint8_t>(PageCredentialsMode::kInclude);
constexpr uint8_t kLastReferrerPolicy =
    static_cast<uint8_t>(PageReferrerPolicy::kUnsafeUrl);
// 1 and net::HIGHEST, which the Page program cannot name.
constexpr uint8_t kLastPriority = 6;
// 1 and net::LOWEST, the lowest that a request is raised to.
constexpr uint8_t kFirstRaisedPriority = 3;
constexpr uint8_t kLastIncremental = 2;
constexpr uint8_t kLastCacheMode = 5;
constexpr uint8_t kLastRedirectMode = 2;

std::string EncodeInt32(int32_t value) {
  return EncodeUint32(static_cast<uint32_t>(value));
}

int32_t DecodeInt32(std::string_view bytes) {
  return static_cast<int32_t>(DecodeUint32(bytes));
}

std::string EncodeInt64(int64_t value) {
  return EncodeUint64(static_cast<uint64_t>(value));
}

int64_t DecodeInt64(std::string_view bytes) {
  return static_cast<int64_t>(DecodeUint64(bytes));
}

// The most redirects that //net follows, URLRequest's kMaxRedirects.
constexpr uint32_t kMostRedirects = 20;

// The fixed part of a response's payload, before its URL.
constexpr size_t kResponseStartedFixedSize = 168;

// The times of a PageLoadTiming, in the order they travel.
std::array<int64_t PageLoadTiming::*, 10> LoadTimingTimes() {
  return {&PageLoadTiming::request_start,
          &PageLoadTiming::domain_lookup_start,
          &PageLoadTiming::domain_lookup_end,
          &PageLoadTiming::connect_start,
          &PageLoadTiming::connect_end,
          &PageLoadTiming::ssl_start,
          &PageLoadTiming::send_start,
          &PageLoadTiming::receive_headers_start,
          &PageLoadTiming::receive_headers_end,
          &PageLoadTiming::receive_non_informational_headers_start};
}

bool IsConsoleLevel(uint8_t level) {
  return level >= static_cast<uint8_t>(ConsoleLevel::kDebug) &&
         level <= static_cast<uint8_t>(ConsoleLevel::kError);
}

// Text in a message can hold any character that a script can, U+FFFF too.
bool IsText(std::string_view text) {
  return base::IsStringUTF8AllowingNoncharacters(text);
}

std::string UnknownType(uint32_t type) {
  return base::StrCat(
      {"message type ", base::NumberToString(type), " is unknown"});
}

std::string WrongWay(uint32_t type, std::string_view goes_to) {
  return base::StrCat(
      {"message type ", base::NumberToString(type), " only goes to ", goes_to});
}

std::string WrongSize(std::string_view message, size_t size) {
  return base::StrCat(
      {"a ", message, " of ", base::NumberToString(size), " bytes"});
}

base::expected<uint32_t, std::string> ReadHello(std::string_view payload) {
  if (payload.size() != 4) {
    return base::unexpected(WrongSize("hello", payload.size()));
  }
  return DecodeUint32(payload);
}

base::expected<std::string, std::string> ReadRefused(std::string payload) {
  if (!IsText(payload)) {
    return base::unexpected("a refusal that is not UTF-8");
  }
  return base::ok(std::move(payload));
}

bool IsName(std::string_view name) {
  return !name.empty() && name.size() <= kMaxNameSize &&
         std::ranges::all_of(name, [](char c) {
           return base::IsAsciiAlphaNumeric(c) || c == '_' || c == '-' ||
                  c == '+' || c == '/';
         });
}

// A name of a protocol, as net names them: "h2", "http/1.1", "unknown".
bool IsProtocolName(std::string_view name) {
  return !name.empty() && name.size() <= kMaxNameSize &&
         std::ranges::all_of(name, [](char c) {
           return base::IsAsciiAlphaNumeric(c) || c == '/' || c == '.' ||
                  c == '-' || c == '_' || c == '+';
         });
}

// A runtime-enabled feature's name, as runtime_enabled_features.json5 has
// them, so that no comma can split one into two.
bool IsFeatureName(std::string_view name) {
  return !name.empty() && name.size() <= kMaxFeatureNameSize &&
         std::ranges::all_of(name, [](char c) {
           return base::IsAsciiAlphaNumeric(c) || c == '_';
         });
}

// A V8 flag as gin writes one, "--name", "--no-name" or "--name=value", whose
// value holds no space, so that V8 reads it as one flag.
bool IsV8Flag(std::string_view flag) {
  if (!flag.starts_with("--") || flag.size() > kMaxV8FlagSize) {
    return false;
  }
  flag.remove_prefix(2u);
  const size_t equals = flag.find('=');
  const std::string_view name = flag.substr(0u, equals);
  const std::string_view value = equals == std::string_view::npos
                                     ? std::string_view()
                                     : flag.substr(equals + 1u);
  return !name.empty() && std::ranges::all_of(name, [](char c) {
    return base::IsAsciiAlphaNumeric(c) || c == '_' || c == '-';
  }) && std::ranges::all_of(value, [](char c) {
    return base::IsAsciiPrintable(c) && c != ' ';
  });
}

base::expected<DeprecatedUnload, std::string> ReadDeprecatedUnload(
    const base::Value* value) {
  const auto not_valid = [](std::string_view what) {
    return base::unexpected(base::StrCat(
        {"a start whose features' \"", kDeprecatedUnloadKey, "\" ", what}));
  };
  const base::DictValue* const dict = value ? value->GetIfDict() : nullptr;
  if (!dict) {
    return not_valid("is not an object");
  }
  for (const auto [key, item] : *dict) {
    if (key != kEnabledKey && key != kAllowListKey && key != kByBucketKey) {
      return not_valid(base::StrCat({"has the unknown key \"", key, "\""}));
    }
  }
  DeprecatedUnload unload;
  const std::optional<bool> enabled = dict->FindBool(kEnabledKey);
  if (!enabled) {
    return not_valid("has no \"enabled\" that is true or false");
  }
  unload.enabled = *enabled;
  const base::Value* const allow_list = dict->Find(kAllowListKey);
  if (!allow_list) {
    return not_valid("has no \"allow_list\"");
  }
  if (!allow_list->is_none()) {
    const base::ListValue* const hosts = allow_list->GetIfList();
    if (!hosts || hosts->size() > kMaxAllowListSize) {
      return not_valid("has an \"allow_list\" that is not a list of hosts");
    }
    unload.allow_list.emplace();
    for (const base::Value& host : *hosts) {
      const std::string* const text = host.GetIfString();
      if (!text || text->empty() || text->size() > kMaxHostSize ||
          !base::IsStringASCII(*text)) {
        return not_valid("has an \"allow_list\" that is not a list of hosts");
      }
      unload.allow_list->push_back(*text);
    }
  }
  const base::Value* const by_bucket = dict->Find(kByBucketKey);
  if (!by_bucket) {
    return not_valid("has no \"by_bucket\"");
  }
  if (!by_bucket->is_none()) {
    const base::DictValue* const rollout = by_bucket->GetIfDict();
    const std::optional<int> percent =
        rollout ? rollout->FindInt(kPercentKey) : std::nullopt;
    const base::Value* const bucket =
        rollout ? rollout->Find(kBucketKey) : nullptr;
    const bool valid = rollout && rollout->size() == 2u && percent &&
                       *percent >= 0 && *percent <= 100 && bucket &&
                       (bucket->is_none() || bucket->is_int());
    if (!valid) {
      return not_valid(
          "has a \"by_bucket\" that is not a percent and a bucket or null");
    }
    unload.by_bucket = DeprecatedUnload::ByBucket{
        .percent = *percent,
        .bucket = bucket->is_int() ? std::optional<int>(bucket->GetInt())
                                   : std::nullopt};
  }
  return unload;
}

base::DictValue WriteDeprecatedUnload(const DeprecatedUnload& unload) {
  base::DictValue dict;
  dict.Set(kEnabledKey, unload.enabled);
  if (unload.allow_list) {
    base::ListValue hosts;
    for (const std::string& host : *unload.allow_list) {
      hosts.Append(host);
    }
    dict.Set(kAllowListKey, std::move(hosts));
  } else {
    dict.Set(kAllowListKey, base::Value());
  }
  if (unload.by_bucket) {
    base::DictValue rollout;
    rollout.Set(kPercentKey, unload.by_bucket->percent);
    if (unload.by_bucket->bucket) {
      rollout.Set(kBucketKey, *unload.by_bucket->bucket);
    } else {
      rollout.Set(kBucketKey, base::Value());
    }
    dict.Set(kByBucketKey, std::move(rollout));
  } else {
    dict.Set(kByBucketKey, base::Value());
  }
  return dict;
}

base::expected<PageFeatures, std::string> ReadFeatures(
    const base::DictValue& dict) {
  for (const auto [key, value] : dict) {
    if (key != kDeprecatedUnloadKey &&
        std::ranges::none_of(kFeatureLists, [key](const FeatureList& list) {
          return list.key == key;
        })) {
      return base::unexpected(base::StrCat(
          {"a start whose features have the unknown key \"", key, "\""}));
    }
  }
  PageFeatures features;
  for (const FeatureList& list : kFeatureLists) {
    const base::ListValue* const items = dict.FindList(list.key);
    if (!items || items->size() > list.most) {
      return base::unexpected(base::StrCat(
          {"a start whose features' \"", list.key,
           "\" is not a list of at most ", base::NumberToString(list.most)}));
    }
    for (const base::Value& item : *items) {
      const std::string* const text = item.GetIfString();
      const bool valid =
          text &&
          (list.key == kV8FlagsKey ? IsV8Flag(*text) : IsFeatureName(*text));
      if (!valid) {
        return base::unexpected(base::StrCat(
            {"a start whose features' \"", list.key, "\" holds ",
             list.key == kV8FlagsKey ? "what is not a V8 flag"
                                     : "what is not a feature's name"}));
      }
      (features.*list.field).push_back(*text);
    }
  }
  base::expected<DeprecatedUnload, std::string> unload =
      ReadDeprecatedUnload(dict.Find(kDeprecatedUnloadKey));
  if (!unload.has_value()) {
    return base::unexpected(std::move(unload).error());
  }
  features.deprecated_unload = *std::move(unload);
  return features;
}

bool IsStartKey(std::string_view key) {
  return key == kWindowStateKey || key == kInvertedColorsKey ||
         key == kMemoryKey || key == kScaleKey || key == kNavigatorKey ||
         key == kFeaturesKey || key == kMediaDevicesKey || key == kGpuKey ||
         key == kAllowPopupsKey ||
         std::ranges::any_of(
             kStartNames,
             [key](const StartName& name) { return name.key == key; }) ||
         std::ranges::any_of(
             kStartNumbers,
             [key](const StartNumber& number) { return number.key == key; }) ||
         std::ranges::any_of(
             StartSettings(),
             [key](const StartSetting& setting) { return setting.key == key; });
}

std::string NotA(std::string_view key, std::string_view what) {
  return base::StrCat({"a start whose \"", key, "\" is not ", what});
}

// Whether `text` is UTF-8 of at most `most` bytes.
bool IsTextOfAtMost(std::string_view text, size_t most) {
  return text.size() <= most && IsText(text);
}

// Returns the text at `key` of `dict`, or nullopt if it is not text of at most
// `most` bytes.
std::optional<std::string> FindText(const base::DictValue& dict,
                                    std::string_view key,
                                    size_t most) {
  const std::string* const value = dict.FindString(key);
  if (!value || !IsTextOfAtMost(*value, most)) {
    return std::nullopt;
  }
  return *value;
}

// Returns the brands of a list such as sec-ch-ua's, each {"brand", "version"},
// or nullopt if `list` is not that.
std::optional<std::vector<PageBrandVersion>> ReadBrands(
    const base::ListValue* list) {
  if (!list || list->size() > kMaxUserAgentDataListSize) {
    return std::nullopt;
  }
  std::vector<PageBrandVersion> brands;
  for (const base::Value& item : *list) {
    if (!item.is_dict() || item.GetDict().size() != 2) {
      return std::nullopt;
    }
    std::optional<std::string> brand =
        FindText(item.GetDict(), "brand", kMaxUserAgentDataTextSize);
    std::optional<std::string> version =
        FindText(item.GetDict(), "version", kMaxUserAgentDataTextSize);
    if (!brand || !version) {
      return std::nullopt;
    }
    brands.push_back({*std::move(brand), *std::move(version)});
  }
  return brands;
}

base::ListValue WriteBrands(const std::vector<PageBrandVersion>& brands) {
  base::ListValue list;
  for (const PageBrandVersion& brand : brands) {
    list.Append(base::DictValue()
                    .Set("brand", brand.brand)
                    .Set("version", brand.version));
  }
  return list;
}

// The texts of the user agent's data, each a field of PageUserAgentData.
struct UserAgentDataText {
  std::string_view key;
  std::string PageUserAgentData::* field;
};
constexpr auto kUserAgentDataTexts = std::to_array<UserAgentDataText>({
    {"platform", &PageUserAgentData::platform},
    {"platform_version", &PageUserAgentData::platform_version},
    {"architecture", &PageUserAgentData::architecture},
    {"bitness", &PageUserAgentData::bitness},
    {"model", &PageUserAgentData::model},
    {"ua_full_version", &PageUserAgentData::ua_full_version},
});

// The keys of the user agent's data beside its texts.
constexpr std::string_view kBrandsKey = "brands";
constexpr std::string_view kFullVersionListKey = "full_version_list";
constexpr std::string_view kMobileKey = "mobile";
constexpr std::string_view kWow64Key = "wow64";
constexpr std::string_view kFormFactorsKey = "form_factors";
constexpr size_t kUserAgentDataKeys = kUserAgentDataTexts.size() + 5;

std::optional<PageUserAgentData> ReadUserAgentData(
    const base::DictValue* dict) {
  if (!dict || dict->size() != kUserAgentDataKeys) {
    return std::nullopt;
  }
  PageUserAgentData data;
  for (const UserAgentDataText& text : kUserAgentDataTexts) {
    std::optional<std::string> value =
        FindText(*dict, text.key, kMaxUserAgentDataTextSize);
    if (!value) {
      return std::nullopt;
    }
    data.*text.field = *std::move(value);
  }
  std::optional<std::vector<PageBrandVersion>> brands =
      ReadBrands(dict->FindList(kBrandsKey));
  std::optional<std::vector<PageBrandVersion>> full_version_list =
      ReadBrands(dict->FindList(kFullVersionListKey));
  const std::optional<bool> mobile = dict->FindBool(kMobileKey);
  const std::optional<bool> wow64 = dict->FindBool(kWow64Key);
  const base::ListValue* const form_factors = dict->FindList(kFormFactorsKey);
  if (!brands || !full_version_list || !mobile || !wow64 || !form_factors ||
      form_factors->size() > kMaxUserAgentDataListSize) {
    return std::nullopt;
  }
  for (const base::Value& form_factor : *form_factors) {
    if (!form_factor.is_string() ||
        !IsTextOfAtMost(form_factor.GetString(), kMaxUserAgentDataTextSize)) {
      return std::nullopt;
    }
    data.form_factors.push_back(form_factor.GetString());
  }
  data.brands = *std::move(brands);
  data.full_version_list = *std::move(full_version_list);
  data.mobile = *mobile;
  data.wow64 = *wow64;
  return data;
}

base::DictValue WriteUserAgentData(const PageUserAgentData& data) {
  base::DictValue dict;
  for (const UserAgentDataText& text : kUserAgentDataTexts) {
    dict.Set(text.key, data.*text.field);
  }
  base::ListValue form_factors;
  for (const std::string& form_factor : data.form_factors) {
    form_factors.Append(form_factor);
  }
  return std::move(dict)
      .Set(kBrandsKey, WriteBrands(data.brands))
      .Set(kFullVersionListKey, WriteBrands(data.full_version_list))
      .Set(kMobileKey, data.mobile)
      .Set(kWow64Key, data.wow64)
      .Set(kFormFactorsKey, std::move(form_factors));
}

std::optional<PageNavigator> ReadNavigator(const base::DictValue* dict) {
  if (!dict || dict->size() != 4) {
    return std::nullopt;
  }
  PageNavigator navigator;
  std::optional<std::string> user_agent =
      FindText(*dict, "user_agent", kMaxNavigatorTextSize);
  std::optional<std::string> platform =
      FindText(*dict, "platform", kMaxUserAgentDataTextSize);
  std::optional<std::string> languages =
      FindText(*dict, "languages", kMaxNavigatorTextSize);
  std::optional<PageUserAgentData> data =
      ReadUserAgentData(dict->FindDict("user_agent_data"));
  if (!user_agent || !platform || !languages || !data) {
    return std::nullopt;
  }
  navigator.user_agent = *std::move(user_agent);
  navigator.platform = *std::move(platform);
  navigator.languages = *std::move(languages);
  navigator.user_agent_data = *std::move(data);
  return navigator;
}

base::DictValue WriteNavigator(const PageNavigator& navigator) {
  return base::DictValue()
      .Set("user_agent", navigator.user_agent)
      .Set("platform", navigator.platform)
      .Set("languages", navigator.languages)
      .Set("user_agent_data", WriteUserAgentData(navigator.user_agent_data));
}

// Returns the GPU that `dict` holds, or nullopt if it is not what Chrome could
// read of one.
std::optional<PageGpu> ReadGpu(const base::DictValue* dict) {
  if (!dict || dict->size() != 5) {
    return std::nullopt;
  }
  std::optional<std::string> vendor =
      FindText(*dict, kVendorKey, kMaxGpuTextSize);
  std::optional<std::string> renderer =
      FindText(*dict, kRendererKey, kMaxGpuTextSize);
  const std::optional<int> vectors = dict->FindInt(kMaxVertexUniformVectorsKey);
  const std::optional<int> samples = dict->FindInt(kMaxSamplesKey);
  const base::ListValue* const formats = dict->FindList(kVideoFormatsKey);
  if (!vendor || vendor->empty() || !renderer || renderer->empty() ||
      !vectors || *vectors < kLeastVertexUniformVectors ||
      *vectors > kMostVertexUniformVectors || !samples ||
      *samples < kLeastMaxSamples || *samples > kMostMaxSamples || !formats) {
    return std::nullopt;
  }
  PageGpu gpu;
  gpu.vendor = *std::move(vendor);
  gpu.renderer = *std::move(renderer);
  gpu.max_vertex_uniform_vectors = *vectors;
  gpu.max_samples = *samples;
  for (const base::Value& format : *formats) {
    const std::string* const name = format.GetIfString();
    if (!name ||
        std::ranges::find(kVideoFormats, *name) == kVideoFormats.end() ||
        std::ranges::contains(gpu.video_formats, *name)) {
      return std::nullopt;
    }
    gpu.video_formats.push_back(*name);
  }
  return gpu;
}

base::DictValue WriteGpu(const PageGpu& gpu) {
  base::ListValue formats;
  for (const std::string& format : gpu.video_formats) {
    formats.Append(format);
  }
  return base::DictValue()
      .Set(kVendorKey, gpu.vendor)
      .Set(kRendererKey, gpu.renderer)
      .Set(kMaxVertexUniformVectorsKey, gpu.max_vertex_uniform_vectors)
      .Set(kMaxSamplesKey, gpu.max_samples)
      .Set(kVideoFormatsKey, std::move(formats));
}

bool IsConnection(const PageConnection& connection) {
  return connection.rtt <= kMostRtt && connection.rtt % 50 == 0 &&
         connection.downlink >= 0 && connection.downlink <= kMostDownlink;
}

std::optional<PageConnection> ReadConnection(const base::DictValue* dict) {
  if (!dict || dict->size() != 2) {
    return std::nullopt;
  }
  const std::optional<int> rtt = dict->FindInt("rtt");
  const std::optional<double> downlink = dict->FindDouble("downlink");
  if (!rtt || !downlink || *rtt < 0) {
    return std::nullopt;
  }
  const PageConnection connection = {.rtt = static_cast<uint32_t>(*rtt),
                                     .downlink = *downlink};
  if (!IsConnection(connection)) {
    return std::nullopt;
  }
  return connection;
}

// What the library sends: the "start" option with the connection of
// about:blank's document, and whether the Session has the caller's fonts.
base::expected<PageStart, std::string> ReadStartPayload(
    std::string_view payload) {
  std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(payload, base::JSON_PARSE_RFC);
  if (!dict) {
    return base::unexpected("a start that is not a JSON object");
  }
  std::optional<base::Value> connection_value = dict->Extract(kConnectionKey);
  const std::optional<PageConnection> connection =
      ReadConnection(connection_value && connection_value->is_dict()
                         ? &connection_value->GetDict()
                         : nullptr);
  if (!connection) {
    return base::unexpected(
        NotA(kConnectionKey, "an rtt and a downlink that Chrome gives"));
  }
  const std::optional<base::Value> windows_fonts =
      dict->Extract(kWindowsFontsKey);
  if (!windows_fonts || !windows_fonts->is_bool()) {
    return base::unexpected(NotA(kWindowsFontsKey, "true or false"));
  }
  base::expected<PageStart, std::string> start = ReadStart(*dict);
  if (start.has_value()) {
    start->connection = *connection;
    start->windows_fonts = windows_fonts->GetBool();
  }
  return start;
}

// A response's digests: how many, then each one's algorithm and bytes.
std::string EncodeUnencodedDigests(
    const std::vector<PageUnencodedDigest>& digests) {
  CHECK_LE(digests.size(), 2u);
  std::string encoded(1, static_cast<char>(digests.size()));
  for (const PageUnencodedDigest& digest : digests) {
    encoded += static_cast<char>(digest.algorithm);
    encoded += digest.digest;
  }
  return encoded;
}

// Takes what EncodeUnencodedDigests() wrote: at most one digest of each
// algorithm, each of its algorithm's size.
bool TakeUnencodedDigests(std::string_view& bytes,
                          std::vector<PageUnencodedDigest>& digests) {
  if (bytes.empty() || static_cast<uint8_t>(bytes[0]) > 2) {
    return false;
  }
  const size_t count = static_cast<uint8_t>(bytes[0]);
  bytes.remove_prefix(1);
  for (size_t i = 0; i < count; ++i) {
    if (bytes.empty()) {
      return false;
    }
    const uint8_t algorithm = static_cast<uint8_t>(bytes[0]);
    size_t size = 0;
    if (algorithm == static_cast<uint8_t>(PageDigestAlgorithm::kSha256)) {
      size = 32;
    } else if (algorithm ==
               static_cast<uint8_t>(PageDigestAlgorithm::kSha512)) {
      size = 64;
    } else {
      return false;
    }
    if (bytes.size() < 1 + size ||
        std::ranges::any_of(digests, [algorithm](const auto& digest) {
          return static_cast<uint8_t>(digest.algorithm) == algorithm;
        })) {
      return false;
    }
    digests.push_back({static_cast<PageDigestAlgorithm>(algorithm),
                       std::string(bytes.substr(1, size))});
    bytes.remove_prefix(1 + size);
  }
  return true;
}

// A request's expected public keys: how many, then each one's size, 32 or 0,
// and its bytes.
std::string EncodeExpectedPublicKeys(const std::vector<std::string>& keys) {
  CHECK_LE(keys.size(), kMaxExpectedPublicKeys);
  std::string encoded(1, static_cast<char>(keys.size()));
  for (const std::string& key : keys) {
    CHECK(key.empty() || key.size() == kEd25519PublicKeySize);
    encoded += static_cast<char>(key.size());
    encoded += key;
  }
  return encoded;
}

// Takes what EncodeExpectedPublicKeys() wrote: keys of 32 bytes, none twice,
// and at most one empty entry.
bool TakeExpectedPublicKeys(std::string_view& bytes,
                            std::vector<std::string>& keys) {
  if (bytes.empty()) {
    return false;
  }
  const size_t count = static_cast<uint8_t>(bytes[0]);
  bytes.remove_prefix(1);
  for (size_t i = 0; i < count; ++i) {
    if (bytes.empty()) {
      return false;
    }
    const size_t size = static_cast<uint8_t>(bytes[0]);
    if ((size != 0 && size != kEd25519PublicKeySize) ||
        bytes.size() < 1 + size) {
      return false;
    }
    std::string key(bytes.substr(1, size));
    if (std::ranges::contains(keys, key)) {
      return false;
    }
    keys.push_back(std::move(key));
    bytes.remove_prefix(1 + size);
  }
  return true;
}

// Whether a request of `kind` may carry expected public keys: those whose
// fetch Blink gives integrity metadata, a script's, a fetch()'s, a sheet's, a
// font's preload and a module's.
bool CarriesIntegrity(PageRequestKind kind) {
  switch (kind) {
    case PageRequestKind::kScript:
    case PageRequestKind::kFetch:
    case PageRequestKind::kStyle:
    case PageRequestKind::kFont:
    case PageRequestKind::kModule:
    case PageRequestKind::kModuleJson:
    case PageRequestKind::kModuleCss:
      return true;
    default:
      return false;
  }
}

// Takes the next part of `bytes`, after its size as a 32-bit number, into
// `part`. Returns false if `bytes` does not hold as much.
bool TakeSized(std::string_view& bytes, std::string_view& part) {
  if (bytes.size() < 4) {
    return false;
  }
  const uint32_t size = DecodeUint32(bytes.substr(0, 4));
  if (size > bytes.size() - 4) {
    return false;
  }
  part = bytes.substr(4, size);
  bytes.remove_prefix(4 + size);
  return true;
}

// Whether `lines` are header lines that a page's script may send: each
// "name: value" and a line feed, with a token for a name, a value with no NUL
// or CR, and no forbidden request header.
std::optional<std::string> CheckHeaderLines(std::string_view lines) {
  while (!lines.empty()) {
    const size_t end = lines.find('\n');
    if (end == std::string_view::npos) {
      return "header lines that do not end in a line feed";
    }
    const std::string_view line = lines.substr(0, end);
    lines.remove_prefix(end + 1);
    const size_t colon = line.find(": ");
    if (colon == std::string_view::npos) {
      return "a header line without a name";
    }
    const std::string_view name = line.substr(0, colon);
    const std::string_view value = line.substr(colon + 2);
    if (!IsHttpToken(name) || !IsValidHeaderValue(value)) {
      return "a header line that is not valid";
    }
    if (IsForbiddenRequestHeader(name, value)) {
      return base::StrCat({"the forbidden request header ", name});
    }
  }
  return std::nullopt;
}

// Why a hyperlink's ping is not what PingLoader::SendLinkAuditPing() makes:
// a keepalive POST of "PING" as text/ping with no referrer, whose other line,
// Ping-To, names where the link goes. The Session adds the rest, and works out
// Ping-From itself.
std::optional<std::string> CheckPing(const PageRequest& request) {
  std::string_view headers = request.headers;
  const bool typed = headers.starts_with(kPingContentTypeLine);
  if (typed) {
    headers.remove_prefix(kPingContentTypeLine.size());
  }
  if (request.method != kPingMethod || request.body != kPingBody ||
      request.reports_upload || !request.keepalive || !request.no_referrer ||
      !typed || !headers.starts_with(kPingToLinePrefix) ||
      !headers.ends_with('\n') || headers.find('\n') != headers.size() - 1) {
    return "a ping that is not a keepalive POST of PING as text/ping with no "
           "referrer and the line Ping-To";
  }
  return std::nullopt;
}

// Whether `type` is a Content-Type that FormSubmission::Create() gives a
// POST: its form's encoding type, which ParseFormEncodingType() makes one of
// three, and for a multipart body its boundary, as
// GenerateUniqueBoundaryString() makes it.
bool IsFormContentType(std::string_view type) {
  if (type == "application/x-www-form-urlencoded" || type == "text/plain") {
    return true;
  }
  constexpr std::string_view kMultipartPrefix =
      "multipart/form-data; boundary=----WebKitFormBoundary";
  constexpr size_t kBoundaryRandomSize = 16;
  return type.size() == kMultipartPrefix.size() + kBoundaryRandomSize &&
         type.starts_with(kMultipartPrefix) &&
         std::ranges::all_of(type.substr(kMultipartPrefix.size()),
                             base::IsAsciiAlphaNumeric<char>);
}

// Why a navigation's request that has a method, header lines or a body is not
// a form's submission as Blink's FormSubmission makes it: a POST of the
// top-level frame, of an iframe or of a frame element's frame, of a body of
// bytes, whose only line is the Content-Type of a form's, or a reload's of one
// with no line, which a document that a javascript: URL or XSLT put in the
// POST's place sends, as
// DocumentLoader::CreateWebNavigationParamsToCloneDocument() keeps the method
// and body but not the Content-Type. The navigations of an object's and an
// embed's frame take none.
std::optional<std::string> CheckFormSubmission(const PageRequest& request) {
  if (request.kind != PageRequestKind::kNavigation &&
      request.kind != PageRequestKind::kIframe &&
      request.kind != PageRequestKind::kFrame) {
    return "a navigation with a method, header lines or a body";
  }
  const std::string_view headers = request.headers;
  const bool typed = headers.starts_with(kContentTypeLinePrefix) &&
                     headers.ends_with('\n') &&
                     IsFormContentType(headers.substr(
                         kContentTypeLinePrefix.size(),
                         headers.size() - kContentTypeLinePrefix.size() - 1));
  if (request.method != "POST" || !request.body ||
      !(typed || (request.reload && headers.empty()))) {
    return "a navigation that is not a POST of a body whose only line is a "
           "form's Content-Type, or a reload's with none";
  }
  return std::nullopt;
}

// Why an EventSource's request is not what EventSource::Connect() makes: a GET
// with no body whose only line, if any, says the last event's ID.
std::optional<std::string> CheckEventSource(const PageRequest& request) {
  const std::string_view headers = request.headers;
  const bool says_last_event_id =
      headers.starts_with(kLastEventIdLinePrefix) && headers.ends_with('\n') &&
      headers.size() > kLastEventIdLinePrefix.size() + 1 &&
      headers.find('\n') == headers.size() - 1;
  if (request.method != "GET" || request.body ||
      (!headers.empty() && !says_last_event_id)) {
    return "an EventSource's request that is not a GET with no body whose only "
           "line says the last event's ID";
  }
  return std::nullopt;
}

// Whether a request that says it is a link's preload as fetch is one that
// PreloadHelper makes: a fetch's GET with no lines and no body, which follows
// its redirects, in mode no-cors with credentials, or cors with the
// credentials mode of its crossorigin attribute. Its cache mode is its
// frame's, which a traversal or a reload sets.
bool IsLinkPreload(const PageRequest& request) {
  const bool cors = request.mode == PageRequestMode::kKindDefault ||
                    request.mode == PageRequestMode::kCors;
  const bool modes =
      cors ? request.credentials != PageCredentialsMode::kOmit
           : request.mode == PageRequestMode::kNoCors &&
                 request.credentials == PageCredentialsMode::kInclude;
  return request.kind == PageRequestKind::kFetch && request.method == "GET" &&
         request.headers.empty() && !request.body && !request.keepalive &&
         !request.deferred && !request.synchronous && !request.streams_body &&
         request.redirect_mode == PageRedirectMode::kFollow && modes;
}

// Whether a request of `kind` may be in `mode` with `credentials`, which 0
// leaves to the kind, as the Page's elements and scripts can ask.
std::optional<std::string> CheckRequestModes(const PageRequest& request) {
  const PageRequestMode mode = request.mode;
  const PageCredentialsMode credentials = request.credentials;
  const bool is_default_mode = mode == PageRequestMode::kKindDefault;
  // Only a fetch's RequestInit sets a cache mode and a redirect mode, but
  // another request may take its frame's force-cache.
  const bool frame_cache_mode =
      request.cache_mode == PageCacheMode::kForceCache &&
      TakesFrameCacheMode(request.kind);
  if (request.kind != PageRequestKind::kFetch &&
      ((request.cache_mode != PageCacheMode::kDefault && !frame_cache_mode) ||
       request.redirect_mode != PageRedirectMode::kFollow)) {
    return "a request with a cache or redirect mode that its kind never has";
  }
  // Request's constructor throws for any other.
  if (request.cache_mode == PageCacheMode::kOnlyIfCached &&
      mode != PageRequestMode::kSameOrigin) {
    return "a request of only the cache in a mode other than same-origin";
  }
  switch (request.kind) {
    case PageRequestKind::kNavigation:
    case PageRequestKind::kIframe:
    case PageRequestKind::kFrame:
    case PageRequestKind::kObject:
    case PageRequestKind::kEmbed:
      if ((!is_default_mode && mode != PageRequestMode::kNavigate) ||
          (credentials != PageCredentialsMode::kKindDefault &&
           credentials != PageCredentialsMode::kInclude)) {
        return "a navigation with a mode or credentials mode of its own";
      }
      return std::nullopt;
    // A worker's script goes in mode same-origin, and what a module worker's
    // top-level graph imports, of the same destination, in mode cors.
    case PageRequestKind::kWorker:
      if (!is_default_mode && mode != PageRequestMode::kSameOrigin &&
          mode != PageRequestMode::kCors) {
        return "a worker's script in a mode other than same-origin or cors";
      }
      return std::nullopt;
    case PageRequestKind::kFetch:
      if (mode == PageRequestMode::kNavigate) {
        return "a fetch in mode navigate";
      }
      return std::nullopt;
    case PageRequestKind::kXhr:
    case PageRequestKind::kModule:
    case PageRequestKind::kModuleJson:
    case PageRequestKind::kModuleCss:
    case PageRequestKind::kPaintWorklet:
      if (!is_default_mode && mode != PageRequestMode::kCors) {
        return "a request in a mode that its kind never has";
      }
      return std::nullopt;
    // An image goes in mode no-cors, or cors with crossorigin, and the other
    // document that SVG's use element names in mode same-origin with
    // credentials, as an image's request.
    case PageRequestKind::kImage:
      if (!is_default_mode && mode != PageRequestMode::kNoCors &&
          mode != PageRequestMode::kCors &&
          mode != PageRequestMode::kSameOrigin) {
        return "a request in a mode that its kind never has";
      }
      if (mode == PageRequestMode::kSameOrigin &&
          credentials != PageCredentialsMode::kKindDefault &&
          credentials != PageCredentialsMode::kInclude) {
        return "an image's request in mode same-origin with a credentials "
               "mode of its own";
      }
      return std::nullopt;
    // An object's or an embed's image goes as an image element's: in mode
    // no-cors with credentials, or in mode cors with the credentials of its
    // crossorigin, of the same origin or included.
    case PageRequestKind::kObjectImage:
    case PageRequestKind::kEmbedImage: {
      const bool includes = credentials == PageCredentialsMode::kKindDefault ||
                            credentials == PageCredentialsMode::kInclude;
      const bool allowed =
          (mode == PageRequestMode::kCors &&
           (includes || credentials == PageCredentialsMode::kSameOrigin)) ||
          ((is_default_mode || mode == PageRequestMode::kNoCors) && includes);
      if (!allowed) {
        return "an object's or an embed's image in a mode or credentials "
               "mode that its kind never has";
      }
      return std::nullopt;
    }
    // A text track goes as a media element's resource: in mode no-cors with
    // credentials, or in mode cors with the credentials of its crossorigin.
    case PageRequestKind::kTrack: {
      const bool includes = credentials == PageCredentialsMode::kKindDefault ||
                            credentials == PageCredentialsMode::kInclude;
      const bool allowed =
          (mode == PageRequestMode::kCors &&
           (includes || credentials == PageCredentialsMode::kSameOrigin)) ||
          ((is_default_mode || mode == PageRequestMode::kNoCors) && includes);
      if (!allowed) {
        return "a text track in a mode or credentials mode that its kind "
               "never has";
      }
      return std::nullopt;
    }
    // A font that a link preloads without crossorigin goes in mode no-cors,
    // where @font-face's goes in cors.
    case PageRequestKind::kFont:
    case PageRequestKind::kScript:
    case PageRequestKind::kStyle:
    case PageRequestKind::kBeacon:
    case PageRequestKind::kFavicon:
    case PageRequestKind::kPrefetch:
      if (!is_default_mode && mode != PageRequestMode::kNoCors &&
          mode != PageRequestMode::kCors) {
        return "a request in a mode that its kind never has";
      }
      return std::nullopt;
    // A hyperlink's ping goes in mode no-cors with credentials, its kind's
    // own.
    case PageRequestKind::kPing:
      if ((!is_default_mode && mode != PageRequestMode::kNoCors) ||
          (credentials != PageCredentialsMode::kKindDefault &&
           credentials != PageCredentialsMode::kInclude)) {
        return "a ping with a mode or credentials mode of its own";
      }
      return std::nullopt;
    // An EventSource's goes in mode cors, with credentials or of the same
    // origin as withCredentials says.
    case PageRequestKind::kEventSource:
      if ((!is_default_mode && mode != PageRequestMode::kCors) ||
          credentials == PageCredentialsMode::kOmit) {
        return "an EventSource's request in a mode or credentials mode that "
               "its kind never has";
      }
      return std::nullopt;
    // A style sheet of XSLT goes in mode same-origin with credentials, its
    // kind's own.
    case PageRequestKind::kXslt:
      if (!is_default_mode ||
          credentials != PageCredentialsMode::kKindDefault) {
        return "a request in a mode that its kind never has";
      }
      return std::nullopt;
  }
  return "a request of an unknown kind";
}

// A violation: its document, whether its policy only reports, its directive,
// effective directive, console message, blocked URL, header and source URL,
// each after its size, and the source's line and column.
base::expected<PageViolation, std::string> ReadViolation(
    std::string_view bytes) {
  if (bytes.size() < 9) {
    return base::unexpected(WrongSize("violation", bytes.size()));
  }
  PageViolation violation;
  violation.document = DecodeUint64(bytes.substr(0, 8));
  const uint8_t report_only = static_cast<uint8_t>(bytes[8]);
  bytes.remove_prefix(9);
  std::string_view parts[6];
  for (std::string_view& part : parts) {
    if (!TakeSized(bytes, part)) {
      return base::unexpected("a violation that does not hold what it says");
    }
  }
  if (bytes.size() != 8 || report_only > 1 ||
      violation.document == kNoDocument) {
    return base::unexpected("a violation that does not hold what it says");
  }
  if (!std::ranges::all_of(parts, IsText)) {
    return base::unexpected("a violation that is not UTF-8");
  }
  violation.report_only = report_only == 1;
  violation.directive = std::string(parts[0]);
  violation.effective_directive = std::string(parts[1]);
  violation.console_message = std::string(parts[2]);
  violation.blocked_url = std::string(parts[3]);
  violation.header = std::string(parts[4]);
  violation.source_url = std::string(parts[5]);
  violation.source_line = DecodeUint32(bytes.substr(0, 4));
  violation.source_column = DecodeUint32(bytes.substr(4, 4));
  return violation;
}

base::expected<PageMixedContent, std::string> ReadMixedContentFound(
    std::string_view bytes) {
  // The two documents, the navigation and the flags.
  constexpr size_t kFixed = 8 + 8 + 8 + 1;
  if (bytes.size() < kFixed) {
    return base::unexpected(WrongSize("mixed content message", bytes.size()));
  }
  PageMixedContent found;
  found.document = DecodeUint64(bytes.substr(0, 8));
  found.mixed_content_document = DecodeUint64(bytes.substr(8, 8));
  found.navigation = DecodeUint64(bytes.substr(16, 8));
  const uint8_t flags = static_cast<uint8_t>(bytes[24]);
  bytes.remove_prefix(kFixed);
  std::string_view parts[4];
  for (std::string_view& part : parts) {
    if (!TakeSized(bytes, part)) {
      return base::unexpected("mixed content that does not hold what it says");
    }
  }
  if (bytes.size() != 8 || (flags & ~kMixedContentFlags) != 0 ||
      found.document == kNoDocument ||
      found.mixed_content_document == kNoDocument) {
    return base::unexpected("mixed content that does not hold what it says");
  }
  if (!std::ranges::all_of(parts, IsText)) {
    return base::unexpected("mixed content that is not UTF-8");
  }
  // The URL that the browser last committed for the document that makes it
  // mixed content, which the console names the page by.
  if (!GURL(parts[3]).is_valid()) {
    return base::unexpected("mixed content of a page whose URL is not valid");
  }
  found.allowed = (flags & kMixedContentAllowed) != 0;
  found.had_redirect = (flags & kMixedContentHadRedirect) != 0;
  found.mixed_content_url = std::string(parts[0]);
  found.url_before_redirects = std::string(parts[1]);
  found.source_url = std::string(parts[2]);
  found.mixed_content_document_url = std::string(parts[3]);
  found.source_line = DecodeUint32(bytes.substr(0, 4));
  found.source_column = DecodeUint32(bytes.substr(4, 4));
  return found;
}

base::expected<PageRequest, std::string> ReadRequest(std::string_view bytes) {
  // The number, the kind, the flags, the mode, the credentials mode, the
  // referrer policy, the priority, whether it is incremental, the cache mode,
  // the redirect mode, what it allows of the cache, the target.
  constexpr size_t kFixedSize = 8 + 1 + 1 + 7 + 1 + 8;
  if (bytes.size() < kFixedSize) {
    return base::unexpected(WrongSize("request", bytes.size()));
  }
  PageRequest request;
  request.number = DecodeUint64(bytes.substr(0, 8));
  if (request.number == kNavigationRequest) {
    return base::unexpected("a request numbered 0, which is the navigation's");
  }
  const uint8_t kind = static_cast<uint8_t>(bytes[8]);
  if (!IsRequestKind(kind)) {
    return base::unexpected(base::StrCat(
        {"a request of the unknown kind ", base::NumberToString(kind)}));
  }
  request.kind = static_cast<PageRequestKind>(kind);
  const uint8_t flags = static_cast<uint8_t>(bytes[9]);
  request.force_preflight = flags & kForcePreflightFlag;
  request.user_activation = flags & kUserActivationFlag;
  request.reload = flags & kReloadFlag;
  request.keepalive = flags & kKeepaliveFlag;
  request.synchronous = flags & kSynchronousFlag;
  request.no_referrer = flags & kNoReferrerFlag;
  request.streams_body = flags & kStreamsBodyFlag;
  request.deferred = flags & kDeferredFlag;
  const uint8_t mode = static_cast<uint8_t>(bytes[10]);
  const uint8_t credentials = static_cast<uint8_t>(bytes[11]);
  const uint8_t referrer_policy = static_cast<uint8_t>(bytes[12]);
  request.priority = static_cast<uint8_t>(bytes[13]);
  request.incremental = static_cast<uint8_t>(bytes[14]);
  const uint8_t cache_mode = static_cast<uint8_t>(bytes[15]);
  const uint8_t redirect_mode = static_cast<uint8_t>(bytes[16]);
  const uint8_t cache_flags = static_cast<uint8_t>(bytes[17]);
  if (mode > kLastRequestMode || credentials > kLastCredentialsMode ||
      referrer_policy > kLastReferrerPolicy ||
      request.priority > kLastPriority ||
      request.incremental > kLastIncremental || cache_mode > kLastCacheMode ||
      redirect_mode > kLastRedirectMode || (cache_flags & ~kCacheFlags) != 0) {
    return base::unexpected("a request with a value out of range");
  }
  request.allows_stale = cache_flags & kAllowsStaleFlag;
  request.mode = static_cast<PageRequestMode>(mode);
  request.credentials = static_cast<PageCredentialsMode>(credentials);
  request.referrer_policy = static_cast<PageReferrerPolicy>(referrer_policy);
  request.cache_mode = static_cast<PageCacheMode>(cache_mode);
  request.redirect_mode = static_cast<PageRedirectMode>(redirect_mode);
  request.target = DecodeUint64(bytes.substr(18, 8));
  bytes.remove_prefix(kFixedSize);
  std::string_view url;
  std::string_view method;
  std::string_view headers;
  std::string_view referrer;
  std::string_view source_url;
  if (!TakeSized(bytes, url) || !TakeSized(bytes, method) ||
      !TakeSized(bytes, headers) || !TakeSized(bytes, referrer) ||
      !TakeExpectedPublicKeys(bytes, request.expected_public_keys) ||
      bytes.empty() || static_cast<uint8_t>(bytes[0]) > 1) {
    return base::unexpected("a request that does not hold what it says");
  }
  // A navigation's: whether a form's submission starts it, and where it
  // started.
  request.form_submission = bytes[0] == 1;
  bytes.remove_prefix(1);
  if (!TakeSized(bytes, source_url) || bytes.size() < 8) {
    return base::unexpected("a request that does not hold what it says");
  }
  request.source_line = DecodeUint32(bytes.substr(0, 4));
  request.source_column = DecodeUint32(bytes.substr(4, 4));
  bytes.remove_prefix(8);
  if (bytes.empty() || static_cast<uint8_t>(bytes[0]) > 1) {
    return base::unexpected("a request that does not hold what it says");
  }
  request.upgrade_if_insecure = bytes[0] == 1;
  bytes.remove_prefix(1);
  if (bytes.empty() || static_cast<uint8_t>(bytes[0]) > 1) {
    return base::unexpected("a request that does not hold what it says");
  }
  request.ping_from = bytes[0] == 1;
  bytes.remove_prefix(1);
  if (bytes.empty() || static_cast<uint8_t>(bytes[0]) > 1) {
    return base::unexpected("a request that does not hold what it says");
  }
  request.link_preload = bytes[0] == 1;
  bytes.remove_prefix(1);
  if (bytes.empty() || static_cast<uint8_t>(bytes[0]) > 2 ||
      (bytes[0] == 0 && bytes.size() != 1)) {
    return base::unexpected("a request that does not hold what it says");
  }
  if (!IsText(url) || !IsText(referrer) || !IsText(source_url)) {
    return base::unexpected(
        "a request whose URL, referrer or source is not UTF-8");
  }
  request.source_url = std::string(source_url);
  request.url = std::string(url);
  request.referrer = std::string(referrer);
  if (!IsHttpToken(method) || IsForbiddenMethod(method)) {
    return base::unexpected("a request with a method that a page cannot send");
  }
  request.method = std::string(method);
  if (std::optional<std::string> why = CheckHeaderLines(headers)) {
    return base::unexpected(base::StrCat({"a request with ", *why}));
  }
  request.headers = std::string(headers);
  if (bytes[0] != 0) {
    request.body = std::string(bytes.substr(1));
    request.reports_upload = bytes[0] == 2;
  }
  const bool without_body = base::EqualsCaseInsensitiveASCII(method, "GET") ||
                            base::EqualsCaseInsensitiveASCII(method, "HEAD");
  if (request.body && without_body) {
    return base::unexpected("a request with a body and the method GET or HEAD");
  }
  const bool navigates = request.kind == PageRequestKind::kNavigation ||
                         IsFrameNavigationKind(request.kind);
  // PrepareResourceRequestForCacheAccess() lets a GET take a stale response,
  // which no navigation goes through.
  if (request.allows_stale && (navigates || request.method != "GET")) {
    return base::unexpected(
        "a request that allows a stale response but is not a subresource's "
        "GET");
  }
  if (request.kind == PageRequestKind::kPing) {
    if (std::optional<std::string> why = CheckPing(request)) {
      return base::unexpected(*why);
    }
  }
  if (request.kind == PageRequestKind::kEventSource) {
    if (std::optional<std::string> why = CheckEventSource(request)) {
      return base::unexpected(*why);
    }
  }
  const bool fetched_by_an_element =
      request.kind != PageRequestKind::kFetch &&
      request.kind != PageRequestKind::kXhr &&
      request.kind != PageRequestKind::kBeacon &&
      request.kind != PageRequestKind::kPing &&
      request.kind != PageRequestKind::kEventSource;
  if (fetched_by_an_element &&
      (request.method != "GET" || !request.headers.empty() || request.body)) {
    if (!navigates) {
      return base::unexpected(
          "a request of an element's kind with a method, header lines or a "
          "body");
    }
    if (std::optional<std::string> why = CheckFormSubmission(request)) {
      return base::unexpected(*why);
    }
  }
  if (std::optional<std::string> why = CheckRequestModes(request)) {
    return base::unexpected(*why);
  }
  if (request.mode == PageRequestMode::kNoCors && request.method != "GET" &&
      request.method != "HEAD" && request.method != "POST") {
    return base::unexpected("a request of mode no-cors with another method");
  }
  if (!navigates && (request.user_activation || request.reload ||
                     request.form_submission || !request.source_url.empty() ||
                     request.source_line != 0 || request.source_column != 0)) {
    return base::unexpected(
        "a request that is not a navigation with a navigation's flags");
  }
  if (navigates && request.upgrade_if_insecure) {
    return base::unexpected("a navigation that asks to upgrade its redirects");
  }
  if (request.ping_from && request.kind != PageRequestKind::kPing) {
    return base::unexpected("a request that is not a ping with Ping-From");
  }
  if (request.link_preload && !IsLinkPreload(request)) {
    return base::unexpected(
        "a link's preload that is not a fetch's GET as an element makes one");
  }
  if (request.keepalive && request.kind != PageRequestKind::kFetch &&
      request.kind != PageRequestKind::kBeacon &&
      request.kind != PageRequestKind::kPing) {
    return base::unexpected("keepalive on a request that is not a fetch");
  }
  if (request.deferred &&
      (!request.keepalive || request.kind != PageRequestKind::kFetch ||
       request.streams_body)) {
    return base::unexpected(
        "a deferred request that is not a keepalive fetch of a known body");
  }
  // A synchronous XMLHttpRequest, and what XSLT loads, which Blink fetches
  // synchronously: a style sheet that it imports or includes, and what
  // document() asks for, a fetch in mode same-origin.
  if (request.synchronous && request.kind != PageRequestKind::kXhr &&
      request.kind != PageRequestKind::kXslt &&
      (request.kind != PageRequestKind::kFetch ||
       request.mode != PageRequestMode::kSameOrigin)) {
    return base::unexpected(
        "a synchronous request that is not an XHR or what XSLT loads");
  }
  if (request.force_preflight && request.kind != PageRequestKind::kXhr) {
    return base::unexpected("a forced preflight of a request not an XHR");
  }
  if (request.reports_upload &&
      (request.kind != PageRequestKind::kXhr || request.synchronous)) {
    return base::unexpected(
        "an upload to hear of, of a request not an asynchronous XHR");
  }
  if (request.no_referrer && !request.referrer.empty()) {
    return base::unexpected("a request with no referrer and a referrer");
  }
  if (request.streams_body && (request.kind != PageRequestKind::kFetch ||
                               request.body || without_body)) {
    return base::unexpected(
        "a body that streams on a request that is not a fetch with a method "
        "that has a body, or that has a body");
  }
  // A frame's navigation always names its target, and a top-level one names
  // the window that it navigates where that is not the asking document's.
  if (request.target == 0 ? IsFrameNavigationKind(request.kind)
                          : !IsFrameNavigationKind(request.kind) &&
                                request.kind != PageRequestKind::kNavigation) {
    return base::unexpected(
        "a target that only a navigation names, and a frame's always names");
  }
  if (!request.expected_public_keys.empty() &&
      !CarriesIntegrity(request.kind)) {
    return base::unexpected(
        "expected public keys on a request of a kind without integrity");
  }
  return request;
}

bool IsSameSite(uint8_t same_site) {
  return same_site <= static_cast<uint8_t>(PageCookieSameSite::kNoRestriction);
}

std::string EncodeSized(std::string_view part) {
  return base::StrCat({EncodeUint32(static_cast<uint32_t>(part.size())), part});
}

// A cookie: a byte of flags, 1 if it is secure, 2 if it is partitioned and 4
// if it expires, a byte of its same-site mode, when it expires, 0 if it does
// not, then its name, value, domain and path, each after its size.
std::string EncodeCookie(const PageCookie& cookie) {
  const char flags =
      static_cast<char>((cookie.secure ? 1 : 0) | (cookie.partitioned ? 2 : 0) |
                        (cookie.expires ? 4 : 0));
  const char same_site = static_cast<char>(cookie.same_site);
  return base::StrCat({std::string_view(&flags, 1),
                       std::string_view(&same_site, 1),
                       EncodeInt64(cookie.expires.value_or(0)),
                       EncodeSized(cookie.name), EncodeSized(cookie.value),
                       EncodeSized(cookie.domain), EncodeSized(cookie.path)});
}

// Takes a cookie from the front of `bytes`. A cookie of the Session's store
// may hold any bytes, which the Page reads as UTF-8 as Blink does.
std::optional<PageCookie> TakeCookie(std::string_view& bytes) {
  if (bytes.size() < 10) {
    return std::nullopt;
  }
  const uint8_t flags = static_cast<uint8_t>(bytes[0]);
  const uint8_t same_site = static_cast<uint8_t>(bytes[1]);
  if (flags > 7 || !IsSameSite(same_site)) {
    return std::nullopt;
  }
  PageCookie cookie;
  cookie.secure = flags & 1;
  cookie.partitioned = flags & 2;
  const int64_t expires = DecodeInt64(bytes.substr(2, 8));
  if (flags & 4) {
    cookie.expires = expires;
  } else if (expires != 0) {
    return std::nullopt;
  }
  cookie.same_site = static_cast<PageCookieSameSite>(same_site);
  bytes.remove_prefix(10);
  std::string_view name;
  std::string_view value;
  std::string_view domain;
  std::string_view path;
  if (!TakeSized(bytes, name) || !TakeSized(bytes, value) ||
      !TakeSized(bytes, domain) || !TakeSized(bytes, path)) {
    return std::nullopt;
  }
  cookie.name = std::string(name);
  cookie.value = std::string(value);
  cookie.domain = std::string(domain);
  cookie.path = std::string(path);
  return cookie;
}

// A question of a CookieStore: its number, a byte, 1 for all cookies and 0
// for those of a name, and the name, empty for all.
base::expected<PageCookieStoreGet, std::string> ReadCookieStoreGet(
    std::string_view payload) {
  if (payload.size() < 9) {
    return base::unexpected(WrongSize("CookieStore question", payload.size()));
  }
  PageCookieStoreGet get;
  get.question = DecodeUint64(payload.substr(0, 8));
  const uint8_t all = static_cast<uint8_t>(payload[8]);
  const std::string_view name = payload.substr(9);
  if (all > 1 || (all == 1 && !name.empty()) || !IsText(name)) {
    return base::unexpected("a question of a CookieStore that is not valid");
  }
  get.all = all == 1;
  get.name = std::string(name);
  return get;
}

// A cookie that a CookieStore sets: the number of the question, when the
// cookie expires, a byte of its same-site mode and one that is 1 if it is
// partitioned, then its name, value, domain, each after its size, and path.
base::expected<PageCookieStoreSet, std::string> ReadCookieStoreSet(
    std::string_view payload) {
  constexpr std::string_view kNotValid =
      "a cookie of a CookieStore that is not valid";
  if (payload.size() < 18) {
    return base::unexpected(WrongSize("CookieStore cookie", payload.size()));
  }
  PageCookieStoreSet set;
  set.question = DecodeUint64(payload.substr(0, 8));
  set.expiry = DecodeInt64(payload.substr(8, 8));
  const uint8_t same_site = static_cast<uint8_t>(payload[16]);
  const uint8_t partitioned = static_cast<uint8_t>(payload[17]);
  if (same_site == static_cast<uint8_t>(PageCookieSameSite::kNone) ||
      !IsSameSite(same_site) || partitioned > 1) {
    return base::unexpected(std::string(kNotValid));
  }
  set.same_site = static_cast<PageCookieSameSite>(same_site);
  set.partitioned = partitioned == 1;
  std::string_view bytes = payload.substr(18);
  std::string_view name;
  std::string_view value;
  std::string_view domain;
  if (!TakeSized(bytes, name) || !TakeSized(bytes, value) ||
      !TakeSized(bytes, domain) || !IsText(name) || !IsText(value) ||
      !IsText(domain) || !IsText(bytes)) {
    return base::unexpected(std::string(kNotValid));
  }
  set.name = std::string(name);
  set.value = std::string(value);
  set.domain = std::string(domain);
  set.path = std::string(bytes);
  return set;
}

base::expected<PageCookieStoreCookies, std::string> ReadCookieStoreCookies(
    std::string_view payload) {
  if (payload.size() < 12) {
    return base::unexpected(
        WrongSize("list of CookieStore cookies", payload.size()));
  }
  PageCookieStoreCookies cookies;
  cookies.question = DecodeUint64(payload.substr(0, 8));
  const uint32_t count = DecodeUint32(payload.substr(8, 4));
  std::string_view bytes = payload.substr(12);
  // Each cookie takes at least 26 bytes, which bounds what to reserve.
  if (count > bytes.size() / 26) {
    return base::unexpected("cookies of a CookieStore that are not valid");
  }
  cookies.cookies.reserve(count);
  for (uint32_t i = 0; i < count; ++i) {
    std::optional<PageCookie> cookie = TakeCookie(bytes);
    if (!cookie) {
      return base::unexpected("cookies of a CookieStore that are not valid");
    }
    cookies.cookies.push_back(*std::move(cookie));
  }
  if (!bytes.empty()) {
    return base::unexpected("cookies of a CookieStore that are not valid");
  }
  return cookies;
}

base::expected<PageCookieStoreChange, std::string> ReadCookieStoreChange(
    std::string_view payload) {
  if (payload.size() < 17 || static_cast<uint8_t>(payload[16]) > 1) {
    return base::unexpected("a change of cookies that is not valid");
  }
  PageCookieStoreChange change;
  change.document = DecodeUint64(payload.substr(0, 8));
  change.subscription = DecodeUint64(payload.substr(8, 8));
  change.deleted = payload[16] == 1;
  std::string_view bytes = payload.substr(17);
  std::optional<PageCookie> cookie = TakeCookie(bytes);
  if (!cookie || !bytes.empty()) {
    return base::unexpected("a change of cookies that is not valid");
  }
  change.cookie = *std::move(cookie);
  return change;
}

// A message of a BroadcastChannel: its name after its size, a byte that is 1
// if it is locked to its agent cluster, and its bytes, which are the rest.
base::expected<PageBroadcast, std::string> ReadBroadcast(
    std::string_view payload) {
  std::string_view name;
  if (!TakeSized(payload, name) || payload.empty()) {
    return base::unexpected(WrongSize("broadcast", payload.size()));
  }
  const uint8_t locked = static_cast<uint8_t>(payload[0]);
  if (locked > 1 || !IsText(name)) {
    return base::unexpected("a broadcast that is not valid");
  }
  PageBroadcast broadcast;
  broadcast.name = std::string(name);
  broadcast.locked = locked == 1;
  broadcast.data = std::string(payload.substr(1));
  return broadcast;
}

// In a document's byte of flags: PageDocumentCommitted's sandboxed_origin,
// credentialless, downloads_sandboxed, holds_record and
// continues_document_sequence.
constexpr uint8_t kSandboxedOriginFlag = 1;
constexpr uint8_t kCredentiallessFlag = 2;
constexpr uint8_t kDownloadsSandboxedFlag = 4;
constexpr uint8_t kHoldsRecordFlag = 8;
constexpr uint8_t kContinuesDocumentSequenceFlag = 16;

// In a frame's byte of attributes: its element's credentialless.
constexpr uint8_t kCredentiallessAttribute = 1;
constexpr uint8_t kDownloadsSandboxedAttribute = 2;

// A document that the Page has made: its ID, a byte for its source, a byte of
// flags, its parent, and for a navigation's response the navigation's number.
base::expected<PageDocumentCommitted, std::string> ReadDocumentCommitted(
    std::string_view payload) {
  // The ID, the source, the flags and the parent, then what the source names.
  constexpr size_t kFixedSize = 8 + 1 + 1 + 8;
  if (payload.size() < kFixedSize) {
    return base::unexpected(WrongSize("document", payload.size()));
  }
  PageDocumentCommitted committed;
  committed.document = DecodeUint64(payload.substr(0, 8));
  const uint8_t source = static_cast<uint8_t>(payload[8]);
  const uint8_t flags = static_cast<uint8_t>(payload[9]);
  if ((flags &
       ~(kSandboxedOriginFlag | kCredentiallessFlag | kDownloadsSandboxedFlag |
         kHoldsRecordFlag | kContinuesDocumentSequenceFlag)) != 0 ||
      ((flags & kHoldsRecordFlag) != 0 &&
       source != static_cast<uint8_t>(PageDocumentSource::kErrorPage))) {
    return base::unexpected("a document that is not valid");
  }
  committed.sandboxed_origin = (flags & kSandboxedOriginFlag) != 0;
  committed.credentialless = (flags & kCredentiallessFlag) != 0;
  committed.downloads_sandboxed = (flags & kDownloadsSandboxedFlag) != 0;
  committed.holds_record = (flags & kHoldsRecordFlag) != 0;
  committed.continues_document_sequence =
      (flags & kContinuesDocumentSequenceFlag) != 0;
  size_t named = 0;
  switch (source) {
    case static_cast<uint8_t>(PageDocumentSource::kInitialEmpty):
      break;
    case static_cast<uint8_t>(PageDocumentSource::kNavigationResponse):
    case static_cast<uint8_t>(PageDocumentSource::kSrcdoc):
    case static_cast<uint8_t>(PageDocumentSource::kErrorPage):
      named = 1;
      break;
    case static_cast<uint8_t>(PageDocumentSource::kAboutBlank):
    case static_cast<uint8_t>(PageDocumentSource::kDataUrl):
    case static_cast<uint8_t>(PageDocumentSource::kBlob):
      named = 2;
      break;
    case static_cast<uint8_t>(PageDocumentSource::kReplacement):
      named = 1;
      break;
    default:
      return base::unexpected("a document that is not valid");
  }
  // A data: or blob: URL's document names its URL after its IDs, a
  // replacement its reason and then its URL, and no other has anything after
  // them.
  const bool is_replacement =
      source == static_cast<uint8_t>(PageDocumentSource::kReplacement);
  const size_t before_url = kFixedSize + 8 * named + (is_replacement ? 1 : 0);
  const bool names_url =
      source == static_cast<uint8_t>(PageDocumentSource::kDataUrl) ||
      source == static_cast<uint8_t>(PageDocumentSource::kBlob) ||
      is_replacement;
  if (names_url ? payload.size() <= before_url : payload.size() != before_url) {
    return base::unexpected("a document that is not valid");
  }
  if (committed.document == kNoDocument) {
    return base::unexpected("a document numbered 0");
  }
  committed.source = static_cast<PageDocumentSource>(source);
  committed.parent = DecodeUint64(payload.substr(10, 8));
  if (committed.parent == committed.document) {
    return base::unexpected("a document that is its own parent");
  }
  switch (committed.source) {
    case PageDocumentSource::kInitialEmpty:
      break;
    case PageDocumentSource::kNavigationResponse:
      committed.navigation = DecodeUint64(payload.substr(18, 8));
      break;
    case PageDocumentSource::kAboutBlank:
      committed.initiator = DecodeUint64(payload.substr(18, 8));
      committed.replaces = DecodeUint64(payload.substr(26, 8));
      break;
    case PageDocumentSource::kDataUrl:
    case PageDocumentSource::kBlob:
      committed.initiator = DecodeUint64(payload.substr(18, 8));
      committed.replaces = DecodeUint64(payload.substr(26, 8));
      committed.url = std::string(payload.substr(34));
      if (!IsText(committed.url)) {
        return base::unexpected("a document that is not valid");
      }
      break;
    case PageDocumentSource::kSrcdoc:
    case PageDocumentSource::kErrorPage:
      committed.replaces = DecodeUint64(payload.substr(18, 8));
      break;
    case PageDocumentSource::kReplacement: {
      committed.replaces = DecodeUint64(payload.substr(18, 8));
      const uint8_t reason = static_cast<uint8_t>(payload[26]);
      if (reason != static_cast<uint8_t>(PageReplacementReason::kXsltResult) &&
          reason != static_cast<uint8_t>(
                        PageReplacementReason::kJavaScriptUrlResult)) {
        return base::unexpected("a document that is not valid");
      }
      committed.reason = static_cast<PageReplacementReason>(reason);
      committed.url = std::string(payload.substr(27));
      if (!IsText(committed.url)) {
        return base::unexpected("a document that is not valid");
      }
      break;
    }
  }
  return committed;
}

base::expected<PageWorkerStarted, std::string> ReadWorkerStarted(
    std::string payload) {
  // The worker, its creator, the source, the flags and the request.
  constexpr size_t kFixedSize = 8 + 8 + 1 + 1 + 8;
  if (payload.size() < kFixedSize) {
    return base::unexpected(WrongSize("worker", payload.size()));
  }
  const std::string_view bytes = payload;
  PageWorkerStarted started;
  started.worker = DecodeUint64(bytes.substr(0, 8));
  started.creator = DecodeUint64(bytes.substr(8, 8));
  const uint8_t source = static_cast<uint8_t>(bytes[16]);
  const uint8_t flags = static_cast<uint8_t>(bytes[17]);
  started.request = DecodeUint64(bytes.substr(18, 8));
  started.url = payload.substr(kFixedSize);
  if (started.worker == kNoDocument || started.creator == kNoDocument ||
      started.worker == started.creator) {
    return base::unexpected("a worker that is not valid");
  }
  if (source < static_cast<uint8_t>(PageWorkerSource::kScriptResponse) ||
      source > static_cast<uint8_t>(PageWorkerSource::kData) || flags > 1) {
    return base::unexpected("a worker with a value out of range");
  }
  started.source = static_cast<PageWorkerSource>(source);
  started.module = flags == 1;
  const bool from_response =
      started.source == PageWorkerSource::kScriptResponse;
  // Only a script's response has a request, never the navigation, and only a
  // blob: URL is named.
  if (from_response != (started.request != kNavigationRequest) ||
      (started.source == PageWorkerSource::kBlob) != !started.url.empty() ||
      !IsText(started.url)) {
    return base::unexpected("a worker whose source does not match the rest");
  }
  return started;
}

bool IsStorageKind(uint8_t kind) {
  return kind == static_cast<uint8_t>(PageStorageKind::kLocal) ||
         kind == static_cast<uint8_t>(PageStorageKind::kSession);
}

std::string EncodeStorageSource(const PageStorageSource& source) {
  return base::StrCat({EncodeUint64(source.token.high()),
                       EncodeUint64(source.token.low()),
                       EncodeSized(source.page_url)});
}

// Takes a PageStorageSource from the start of `bytes`. Returns false if
// `bytes` does not hold one.
bool TakeStorageSource(std::string_view& bytes, PageStorageSource& source) {
  if (bytes.size() < 16) {
    return false;
  }
  const uint64_t high = DecodeUint64(bytes.substr(0, 8));
  const uint64_t low = DecodeUint64(bytes.substr(8, 8));
  bytes.remove_prefix(16);
  std::string_view page_url;
  if (!TakeSized(bytes, page_url) || !IsText(page_url)) {
    return false;
  }
  source.token = base::Token(high, low);
  source.page_url = std::string(page_url);
  return true;
}

base::expected<PageStorageBind, std::string> ReadStorageBind(
    std::string_view payload) {
  if (payload.size() != 17) {
    return base::unexpected(WrongSize("storage area", payload.size()));
  }
  PageStorageBind bind;
  bind.area = DecodeUint64(payload.substr(0, 8));
  const uint8_t kind = static_cast<uint8_t>(payload[8]);
  bind.observer = DecodeUint64(payload.substr(9, 8));
  if (!IsStorageKind(kind)) {
    return base::unexpected(base::StrCat(
        {"a storage area of the unknown kind ", base::NumberToString(kind)}));
  }
  bind.kind = static_cast<PageStorageKind>(kind);
  return bind;
}

base::expected<PageStorageMutation, std::string> ReadStorageMutation(
    PageMessage type,
    std::string_view payload) {
  PageStorageMutation mutation;
  if (payload.size() < 8) {
    return base::unexpected(WrongSize("change to storage", payload.size()));
  }
  mutation.area = DecodeUint64(payload.substr(0, 8));
  payload.remove_prefix(8);
  if (type == PageMessage::kStorageDeleteAll) {
    if (payload.size() < 8) {
      return base::unexpected(WrongSize("change to storage", payload.size()));
    }
    mutation.observer = DecodeUint64(payload.substr(0, 8));
    payload.remove_prefix(8);
  }
  if (!TakeStorageSource(payload, mutation.source)) {
    return base::unexpected("a change to storage that is not valid");
  }
  switch (type) {
    case PageMessage::kStoragePut: {
      std::string_view key;
      if (!TakeSized(payload, key)) {
        return base::unexpected("a change to storage that is not valid");
      }
      mutation.key = std::string(key);
      mutation.value = std::string(payload);
      break;
    }
    case PageMessage::kStorageDelete:
      mutation.key = std::string(payload);
      break;
    default:
      if (!payload.empty()) {
        return base::unexpected("a change to storage that is not valid");
      }
  }
  return mutation;
}

base::expected<PageStorageEntries, std::string> ReadStorageEntries(
    std::string_view payload) {
  if (payload.size() < 9 || static_cast<uint8_t>(payload[8]) > 1) {
    return base::unexpected(
        WrongSize("storage area's entries", payload.size()));
  }
  PageStorageEntries entries;
  entries.area = DecodeUint64(payload.substr(0, 8));
  entries.last = payload[8] == 1;
  payload.remove_prefix(9);
  while (!payload.empty()) {
    std::string_view key;
    std::string_view value;
    if (!TakeSized(payload, key) || !TakeSized(payload, value)) {
      return base::unexpected("a storage area's entries that are not valid");
    }
    entries.entries.emplace_back(key, value);
  }
  return entries;
}

// Takes what follows a byte that is 1 if it does, as an old value.
bool TakeOldValue(std::string_view bytes,
                  std::optional<std::string>& old_value) {
  if (bytes.empty() || static_cast<uint8_t>(bytes[0]) > 1 ||
      (bytes[0] == 0 && bytes.size() != 1)) {
    return false;
  }
  if (bytes[0] == 1) {
    old_value = std::string(bytes.substr(1));
  }
  return true;
}

base::expected<PageStorageEvent, std::string> ReadStorageEvent(
    PageMessage type,
    std::string_view payload) {
  PageStorageEvent event;
  if (payload.size() < 8) {
    return base::unexpected(WrongSize("storage event", payload.size()));
  }
  event.observer = DecodeUint64(payload.substr(0, 8));
  payload.remove_prefix(8);
  if (type == PageMessage::kStorageAllDeleted) {
    if (payload.empty() || static_cast<uint8_t>(payload[0]) > 1) {
      return base::unexpected("a storage event that is not valid");
    }
    event.was_nonempty = payload[0] == 1;
    payload.remove_prefix(1);
  }
  if (!TakeStorageSource(payload, event.source)) {
    return base::unexpected("a storage event that is not valid");
  }
  bool valid = true;
  switch (type) {
    case PageMessage::kStorageKeyChanged: {
      std::string_view key;
      std::string_view new_value;
      valid = TakeSized(payload, key) && TakeSized(payload, new_value) &&
              TakeOldValue(payload, event.old_value);
      event.key = std::string(key);
      event.new_value = std::string(new_value);
      break;
    }
    case PageMessage::kStorageKeyChangeFailed:
      event.key = std::string(payload);
      break;
    case PageMessage::kStorageKeyDeleted: {
      std::string_view key;
      valid = TakeSized(payload, key) && TakeOldValue(payload, event.old_value);
      event.key = std::string(key);
      break;
    }
    default:
      valid = payload.empty();
  }
  if (!valid) {
    return base::unexpected("a storage event that is not valid");
  }
  return event;
}

base::expected<PageUploadProgress, std::string> ReadUploadProgress(
    std::string_view bytes) {
  if (bytes.size() != 24) {
    return base::unexpected(
        WrongSize("report of upload progress", bytes.size()));
  }
  PageUploadProgress progress;
  progress.number = DecodeUint64(bytes.substr(0, 8));
  progress.position = DecodeUint64(bytes.substr(8, 8));
  progress.size = DecodeUint64(bytes.substr(16, 8));
  if (progress.size == 0 || progress.position > progress.size) {
    return base::unexpected("an upload past the end of its body");
  }
  return progress;
}

constexpr uint8_t ToByte(network::CorsError error) {
  switch (error) {
    case network::CorsError::kInsecureLocalNetwork:
      return 1;
    case network::CorsError::kInvalidLocalNetworkAccess:
      return 2;
    case network::CorsError::kLocalNetworkAccessPermissionDenied:
      return 3;
  }
}

constexpr uint8_t ToByte(network::IPAddressSpace space) {
  switch (space) {
    case network::IPAddressSpace::kUnknown:
      return 0;
    case network::IPAddressSpace::kLoopback:
      return 1;
    case network::IPAddressSpace::kLocal:
      return 2;
    case network::IPAddressSpace::kPublic:
      return 3;
  }
}

// The one of `values` that ToByte() makes `byte` of, or nullopt.
template <typename T, size_t N>
std::optional<T> FromByte(const std::array<T, N>& values, char byte) {
  const auto found = std::ranges::find(values, static_cast<uint8_t>(byte),
                                       [](T value) { return ToByte(value); });
  return found == values.end() ? std::nullopt : std::optional<T>(*found);
}

base::expected<PageCorsError, std::string> ReadCorsError(
    std::string_view payload) {
  constexpr std::array kErrors = {
      network::CorsError::kInsecureLocalNetwork,
      network::CorsError::kInvalidLocalNetworkAccess,
      network::CorsError::kLocalNetworkAccessPermissionDenied};
  constexpr std::array kSpaces = {
      network::IPAddressSpace::kUnknown, network::IPAddressSpace::kLoopback,
      network::IPAddressSpace::kLocal, network::IPAddressSpace::kPublic};
  if (payload.size() != 11) {
    return base::unexpected(
        WrongSize("error of a request's address", payload.size()));
  }
  const std::optional<network::CorsError> error = FromByte(kErrors, payload[8]);
  const std::optional<network::IPAddressSpace> resource =
      FromByte(kSpaces, payload[9]);
  const std::optional<network::IPAddressSpace> inconsistent =
      FromByte(kSpaces, payload[10]);
  if (!error || !resource || !inconsistent) {
    return base::unexpected("an error of a request's address of no kind");
  }
  // A request that connects again finds another address space than before, and
  // the other two errors are of an address that is not public.
  const bool valid =
      *error == network::CorsError::kInvalidLocalNetworkAccess
          ? *resource != *inconsistent
          : (*resource == network::IPAddressSpace::kLoopback ||
             *resource == network::IPAddressSpace::kLocal) &&
                *inconsistent == network::IPAddressSpace::kUnknown;
  if (!valid) {
    return base::unexpected(
        "an error of a request's address in address spaces that do not give "
        "it");
  }
  return PageCorsError{.number = DecodeUint64(payload.substr(0, 8)),
                       .status = {.cors_error = *error,
                                  .resource_address_space = *resource,
                                  .inconsistent_address_space = *inconsistent}};
}

// What the last byte of a PageLocalNetworkQuestion says.
inline constexpr uint8_t kReadsLocalNetworkPermissions = 0;
inline constexpr uint8_t kAsksForLocalNetwork = 1;
inline constexpr uint8_t kAsksForLoopbackNetwork = 2;

base::expected<PageLocalNetworkQuestion, std::string> ReadLocalNetworkQuestion(
    std::string_view payload) {
  if (payload.size() != 9) {
    return base::unexpected(
        WrongSize("question for local network permissions", payload.size()));
  }
  PageLocalNetworkQuestion question;
  question.number = DecodeUint64(payload.substr(0, 8));
  switch (static_cast<uint8_t>(payload[8])) {
    case kReadsLocalNetworkPermissions:
      // 0 is the number of a change that no question asked for.
      if (question.number == 0) {
        return base::unexpected(
            "a question for local network permissions without a number");
      }
      return question;
    case kAsksForLocalNetwork:
      question.asked_for = network::IPAddressSpace::kLocal;
      break;
    case kAsksForLoopbackNetwork:
      question.asked_for = network::IPAddressSpace::kLoopback;
      break;
    default:
      return base::unexpected(
          "a question for local network permissions that asks for neither");
  }
  if (question.number != 0) {
    return base::unexpected(
        "an ask for a local network permission with a number");
  }
  return question;
}

// The flags of PageLocalNetworkPermissions.
inline constexpr uint8_t kLocalNetworkRefused = 1;
inline constexpr uint8_t kLoopbackNetworkRefused = 2;

base::expected<PageLocalNetworkPermissions, std::string>
ReadLocalNetworkPermissions(std::string_view payload) {
  if (payload.size() != 17) {
    return base::unexpected(
        WrongSize("report of local network permissions", payload.size()));
  }
  const uint8_t flags = static_cast<uint8_t>(payload[16]);
  if ((flags & ~(kLocalNetworkRefused | kLoopbackNetworkRefused)) != 0) {
    return base::unexpected(
        "a report of local network permissions with an unknown flag");
  }
  PageLocalNetworkPermissions permissions;
  permissions.context = DecodeUint64(payload.substr(0, 8));
  permissions.question = DecodeUint64(payload.substr(8, 8));
  permissions.refusals.local_network = (flags & kLocalNetworkRefused) != 0;
  permissions.refusals.loopback_network =
      (flags & kLoopbackNetworkRefused) != 0;
  if (permissions.context == kNoDocument) {
    return base::unexpected(
        "a report of local network permissions for no context");
  }
  return permissions;
}

base::expected<PageCredit, std::string> ReadCredit(std::string_view payload) {
  if (payload.size() != 12) {
    return base::unexpected(WrongSize("credit", payload.size()));
  }
  PageCredit credit;
  credit.number = DecodeUint64(payload.substr(0, 8));
  credit.bytes = DecodeUint32(payload.substr(8, 4));
  if (credit.bytes == 0 || credit.bytes > kBodyWindow) {
    return base::unexpected(base::StrCat(
        {"a credit of ", base::NumberToString(credit.bytes), " bytes"}));
  }
  return credit;
}

base::expected<PageIsolation, std::string> ReadIsolation(
    std::string_view payload) {
  if (payload.size() != 12) {
    return base::unexpected(
        WrongSize("cross-origin isolation", payload.size()));
  }
  PageIsolation isolation;
  isolation.navigation = DecodeUint64(payload.substr(0, 8));
  const uint8_t value = static_cast<uint8_t>(payload[8]);
  if (value >
      static_cast<uint8_t>(
          PageCrossOriginIsolation::kCoopAndCoepAndDocumentIsolationPolicy)) {
    return base::unexpected(base::StrCat(
        {"an isolation of the unknown kind ", base::NumberToString(value)}));
  }
  isolation.isolation = static_cast<PageCrossOriginIsolation>(value);
  const uint8_t policy = static_cast<uint8_t>(payload[9]);
  if (policy > static_cast<uint8_t>(PageEmbedderPolicy::kRequireCorp)) {
    return base::unexpected(
        base::StrCat({"an embedder policy of the unknown kind ",
                      base::NumberToString(policy)}));
  }
  isolation.embedder_policy = static_cast<PageEmbedderPolicy>(policy);
  const uint8_t opener_policy = static_cast<uint8_t>(payload[10]);
  if (opener_policy >
      static_cast<uint8_t>(PageOpenerPolicy::kNoopenerAllowPopups)) {
    return base::unexpected(
        base::StrCat({"an opener policy of the unknown kind ",
                      base::NumberToString(opener_policy)}));
  }
  isolation.opener_policy = static_cast<PageOpenerPolicy>(opener_policy);
  isolation.flags = static_cast<uint8_t>(payload[11]);
  if ((isolation.flags & ~kIsolationCoopSwap) != 0) {
    return base::unexpected(base::StrCat(
        {"an isolation with the unknown flags ",
         base::NumberToString(isolation.flags & ~kIsolationCoopSwap)}));
  }
  return isolation;
}

base::expected<PageAgentClusterRequest, std::string> ReadAgentClusterRequest(
    std::string_view payload) {
  if (payload.size() <= 9 || !IsText(payload.substr(9))) {
    return base::unexpected(
        "an agent cluster request that names no URL in UTF-8");
  }
  // Bits 0 and 1 for what the response asks for, and bit 2 for a refusal
  // after the frame host was picked.
  const uint8_t value = static_cast<uint8_t>(payload[8]);
  if ((value & 3) > static_cast<uint8_t>(OriginAgentClusterValue::kFalse) ||
      value > 7) {
    return base::unexpected(
        base::StrCat({"an agent cluster request of the unknown value ",
                      base::NumberToString(value)}));
  }
  PageAgentClusterRequest request;
  request.navigation = DecodeUint64(payload.substr(0, 8));
  request.requested = static_cast<OriginAgentClusterValue>(value & 3);
  request.refused_after_frame_host_picked = (value & 4) != 0;
  request.url = payload.substr(9);
  return request;
}

bool ReadPolicyNode(MessageReader& reader, PolicyNode& node) {
  uint32_t count = 0;
  if (!reader.U32(count)) {
    return false;
  }
  for (uint32_t i = 0; i < count; ++i) {
    PolicyMessage message;
    if (!reader.Bool(message.is_error) || !reader.Sized(message.text) ||
        !IsText(message.text)) {
      return false;
    }
    node.messages.push_back(std::move(message));
  }
  if (!reader.U32(count)) {
    return false;
  }
  for (uint32_t i = 0; i < count; ++i) {
    PolicyEntry entry;
    uint32_t tokens = 0;
    if (!reader.Sized(entry.feature) || !IsText(entry.feature) ||
        !reader.U32(tokens)) {
      return false;
    }
    for (uint32_t j = 0; j < tokens; ++j) {
      std::string token;
      if (!reader.Sized(token) || !IsText(token)) {
        return false;
      }
      entry.tokens.push_back(std::move(token));
    }
    node.entries.push_back(std::move(entry));
  }
  return true;
}

// The flags of a kPermissionsPolicy.
constexpr uint8_t kPolicyExpectsNoLinkedResources = 1;

base::expected<PagePermissionsPolicy, std::string> ReadPermissionsPolicy(
    std::string_view payload) {
  PagePermissionsPolicy policy;
  uint8_t flags = 0;
  MessageReader reader(payload);
  if (!reader.U64(policy.navigation) ||
      !ReadPolicyNode(reader, policy.headers.feature_policy) ||
      !ReadPolicyNode(reader, policy.headers.permissions_policy) ||
      !reader.Byte(flags) || !reader.AtEnd()) {
    return base::unexpected("a permissions policy that is not valid");
  }
  if ((flags & ~kPolicyExpectsNoLinkedResources) != 0) {
    return base::unexpected(base::StrCat(
        {"a permissions policy with the unknown flags ",
         base::NumberToString(flags & ~kPolicyExpectsNoLinkedResources)}));
  }
  policy.expects_no_linked_resources = flags != 0;
  return policy;
}

void WritePolicyNode(const PolicyNode& node, MessageWriter& writer) {
  writer.U32(static_cast<uint32_t>(node.messages.size()));
  for (const PolicyMessage& message : node.messages) {
    writer.Bool(message.is_error);
    writer.Sized(message.text);
  }
  writer.U32(static_cast<uint32_t>(node.entries.size()));
  for (const PolicyEntry& entry : node.entries) {
    writer.Sized(entry.feature);
    writer.U32(static_cast<uint32_t>(entry.tokens.size()));
    for (const std::string& token : entry.tokens) {
      writer.Sized(token);
    }
  }
}

base::expected<PageRequestBodyPart, std::string> ReadRequestBodyPart(
    std::string payload) {
  if (payload.size() <= 8 || payload.size() > 8 + kBodyWindow) {
    return base::unexpected(
        WrongSize("part of a request's body", payload.size()));
  }
  PageRequestBodyPart part;
  part.number = DecodeUint64(std::string_view(payload).substr(0, 8));
  payload.erase(0, 8);
  part.bytes = std::move(payload);
  return part;
}

base::expected<PageRequestBodyEnded, std::string> ReadRequestBodyEnded(
    std::string_view payload) {
  if (payload.size() != 9 || static_cast<uint8_t>(payload[8]) > 1) {
    return base::unexpected(
        WrongSize("end of a request's body", payload.size()));
  }
  PageRequestBodyEnded ended;
  ended.number = DecodeUint64(payload.substr(0, 8));
  ended.errored = payload[8] == 1;
  return ended;
}

base::expected<PageResponseStarted, std::string> ReadResponseStarted(
    std::string_view bytes) {
  if (bytes.size() < kResponseStartedFixedSize) {
    return base::unexpected(WrongSize("response", bytes.size()));
  }
  PageResponseStarted response;
  response.number = DecodeUint64(bytes.substr(0, 8));
  response.status = DecodeInt32(bytes.substr(8, 4));
  const uint8_t redirected = static_cast<uint8_t>(bytes[12]);
  const uint8_t cors = static_cast<uint8_t>(bytes[13]);
  const uint8_t spdy = static_cast<uint8_t>(bytes[14]);
  const uint8_t alpn = static_cast<uint8_t>(bytes[15]);
  response.navigation_start =
      static_cast<int64_t>(DecodeUint64(bytes.substr(16, 8)));
  response.connection.rtt = DecodeUint32(bytes.substr(24, 4));
  response.connection.downlink =
      base::bit_cast<double>(DecodeUint64(bytes.substr(28, 8)));
  size_t offset = 36;
  bool times_valid = true;
  for (int64_t PageLoadTiming::* time : LoadTimingTimes()) {
    response.timing.*time = DecodeInt64(bytes.substr(offset, 8));
    times_valid = times_valid && response.timing.*time >= 0;
    offset += 8;
  }
  const uint8_t socket_reused = static_cast<uint8_t>(bytes[116]);
  const uint8_t timing_allow_passed = static_cast<uint8_t>(bytes[117]);
  const uint8_t validated = static_cast<uint8_t>(bytes[118]);
  const uint8_t cross_origin_redirect = static_cast<uint8_t>(bytes[119]);
  const uint8_t restarted = static_cast<uint8_t>(bytes[120]);
  const uint8_t opaque = static_cast<uint8_t>(bytes[121]);
  const uint8_t posted = static_cast<uint8_t>(bytes[122]);
  const uint8_t async_revalidation_requested = static_cast<uint8_t>(bytes[123]);
  response.received_bytes = DecodeInt64(bytes.substr(124, 8));
  response.redirect_count = DecodeUint32(bytes.substr(132, 4));
  response.first_request_start = DecodeInt64(bytes.substr(136, 8));
  response.last_redirect_end = DecodeInt64(bytes.substr(144, 8));
  response.critical_ch_restart = DecodeInt64(bytes.substr(152, 8));
  response.padding = DecodeInt64(bytes.substr(160, 8));
  bytes.remove_prefix(kResponseStartedFixedSize);
  if (!times_valid || socket_reused > 1 || timing_allow_passed > 1 ||
      validated > 1 || cross_origin_redirect > 1 || restarted > 1 ||
      opaque > 1 || (opaque == 1 && cors == 1) ||
      async_revalidation_requested > 1 || response.received_bytes < 0 ||
      response.redirect_count > kMostRedirects ||
      response.first_request_start < 0 || response.last_redirect_end < 0 ||
      response.critical_ch_restart < 0) {
    return base::unexpected("a response whose timing //net cannot give");
  }
  // An opaque response has one, and an opaque redirect's, which a fetch() of
  // redirect mode manual makes of it.
  const bool redirect = response.status == 301 || response.status == 302 ||
                        response.status == 303 || response.status == 307 ||
                        response.status == 308;
  if (response.padding < 0 || response.padding >= kResponsePaddingRange ||
      (response.padding != 0 && opaque == 0 && !redirect)) {
    return base::unexpected("a response whose padding it cannot have");
  }
  response.timing.socket_reused = socket_reused == 1;
  response.timing_allow_passed = timing_allow_passed == 1;
  response.validated = validated == 1;
  response.cross_origin_redirect = cross_origin_redirect == 1;
  response.restarted_for_critical_ch = restarted == 1;
  response.opaque = opaque == 1;
  response.async_revalidation_requested = async_revalidation_requested == 1;
  std::string_view url;
  std::string_view status_text;
  std::string_view connection_info;
  std::string_view alpn_negotiated_protocol;
  std::string_view referrer;
  std::string_view sniffed_mime_type;
  if (response.status < 0 || redirected > 1 || cors > 1 || spdy > 1 ||
      alpn > 1 || posted > 1 || !IsConnection(response.connection) ||
      !TakeSized(bytes, url) || !TakeSized(bytes, status_text) ||
      !TakeSized(bytes, connection_info) ||
      !TakeSized(bytes, alpn_negotiated_protocol) ||
      !TakeSized(bytes, referrer) || !TakeSized(bytes, sniffed_mime_type) ||
      !TakeUnencodedDigests(bytes, response.unencoded_digests)) {
    return base::unexpected("a response that does not hold what it says");
  }
  if (!IsText(url) || !IsText(referrer)) {
    return base::unexpected("a response whose URL is not UTF-8");
  }
  if (!IsProtocolName(connection_info) ||
      !IsProtocolName(alpn_negotiated_protocol)) {
    return base::unexpected("a response whose protocol is not a name");
  }
  if (!sniffed_mime_type.empty() && !IsSniffedMimeType(sniffed_mime_type)) {
    return base::unexpected("a response whose sniffed type is not a type");
  }
  response.redirected = redirected == 1;
  response.cors = cors == 1;
  response.was_fetched_via_spdy = spdy == 1;
  response.was_alpn_negotiated = alpn == 1;
  response.url = std::string(url);
  response.status_text = std::string(status_text);
  response.connection_info = std::string(connection_info);
  response.alpn_negotiated_protocol = std::string(alpn_negotiated_protocol);
  response.referrer = std::string(referrer);
  response.posted = posted == 1;
  response.sniffed_mime_type = std::string(sniffed_mime_type);
  response.headers = std::string(bytes);
  return response;
}

base::expected<PageResponseBody, std::string> ReadResponseBody(
    std::string payload) {
  if (payload.size() < 9 || payload.size() > 8 + kBodyWindow) {
    return base::unexpected(WrongSize("body", payload.size()));
  }
  PageResponseBody body;
  body.number = DecodeUint64(std::string_view(payload).substr(0, 8));
  body.bytes = payload.substr(8);
  return body;
}

base::expected<PageResponseEnded, std::string> ReadResponseEnded(
    std::string_view payload) {
  if (payload.size() < 36) {
    return base::unexpected(
        base::StrCat({"an end of a response of ",
                      base::NumberToString(payload.size()), " bytes"}));
  }
  PageResponseEnded ended;
  ended.number = DecodeUint64(payload.substr(0, 8));
  ended.net_error = DecodeInt32(payload.substr(8, 4));
  ended.encoded_body_size = DecodeInt64(payload.substr(12, 8));
  ended.received_bytes = DecodeInt64(payload.substr(20, 8));
  ended.completion_time = DecodeInt64(payload.substr(28, 8));
  if (ended.net_error > 0) {
    return base::unexpected(
        base::StrCat({"the end of a response with the net error ",
                      base::NumberToString(ended.net_error)}));
  }
  if (ended.encoded_body_size < 0 || ended.received_bytes < 0 ||
      ended.completion_time < 0) {
    return base::unexpected("the end of a response that //net cannot give");
  }
  if (payload.size() - 36 > kBodyWindow) {
    return base::unexpected(base::StrCat(
        {"an end of a response with ",
         base::NumberToString(payload.size() - 36), " bytes of its body"}));
  }
  ended.body = std::string(payload.substr(36));
  return ended;
}

}  // namespace

bool IsSniffedMimeType(std::string_view type) {
  constexpr size_t kMaxSniffedMimeTypeSize = 128;
  const size_t slash = type.find('/');
  return type.size() <= kMaxSniffedMimeTypeSize &&
         slash != std::string_view::npos && slash > 0 &&
         slash + 1 < type.size() &&
         type.find('/', slash + 1) == std::string_view::npos &&
         std::ranges::all_of(type, [](char c) {
           return base::IsAsciiLower(c) || base::IsAsciiDigit(c) || c == '/' ||
                  c == '.' || c == '-' || c == '_' || c == '+';
         });
}

PageViolation::PageViolation() = default;
PageViolation::PageViolation(const PageViolation&) = default;
PageViolation::PageViolation(PageViolation&&) = default;
PageViolation& PageViolation::operator=(const PageViolation&) = default;
PageViolation& PageViolation::operator=(PageViolation&&) = default;
PageViolation::~PageViolation() = default;

PageMixedContent::PageMixedContent() = default;
PageMixedContent::PageMixedContent(const PageMixedContent&) = default;
PageMixedContent::PageMixedContent(PageMixedContent&&) = default;
PageMixedContent& PageMixedContent::operator=(const PageMixedContent&) =
    default;
PageMixedContent& PageMixedContent::operator=(PageMixedContent&&) = default;
PageMixedContent::~PageMixedContent() = default;

PageRequest::PageRequest() = default;
PageRequest::PageRequest(const PageRequest&) = default;
PageRequest& PageRequest::operator=(const PageRequest&) = default;
PageRequest::PageRequest(PageRequest&&) = default;
PageRequest& PageRequest::operator=(PageRequest&&) = default;
PageRequest::~PageRequest() = default;

PageResponseStarted::PageResponseStarted() = default;
PageResponseStarted::PageResponseStarted(const PageResponseStarted&) = default;
PageResponseStarted& PageResponseStarted::operator=(
    const PageResponseStarted&) = default;
PageResponseStarted::PageResponseStarted(PageResponseStarted&&) = default;
PageResponseStarted& PageResponseStarted::operator=(PageResponseStarted&&) =
    default;
PageResponseStarted::~PageResponseStarted() = default;

PageCookie::PageCookie() = default;
PageCookie::PageCookie(const PageCookie&) = default;
PageCookie& PageCookie::operator=(const PageCookie&) = default;
PageCookie::PageCookie(PageCookie&&) = default;
PageCookie& PageCookie::operator=(PageCookie&&) = default;
PageCookie::~PageCookie() = default;

PageCookieStoreSet::PageCookieStoreSet() = default;
PageCookieStoreSet::PageCookieStoreSet(PageCookieStoreSet&&) = default;
PageCookieStoreSet& PageCookieStoreSet::operator=(PageCookieStoreSet&&) =
    default;
PageCookieStoreSet::~PageCookieStoreSet() = default;

PageCookieStoreCookies::PageCookieStoreCookies() = default;
PageCookieStoreCookies::PageCookieStoreCookies(PageCookieStoreCookies&&) =
    default;
PageCookieStoreCookies& PageCookieStoreCookies::operator=(
    PageCookieStoreCookies&&) = default;
PageCookieStoreCookies::~PageCookieStoreCookies() = default;

PageBroadcast::PageBroadcast() = default;
PageBroadcast::PageBroadcast(const PageBroadcast&) = default;
PageBroadcast& PageBroadcast::operator=(const PageBroadcast&) = default;
PageBroadcast::PageBroadcast(PageBroadcast&&) = default;
PageBroadcast& PageBroadcast::operator=(PageBroadcast&&) = default;
PageBroadcast::~PageBroadcast() = default;

PageStorageSource::PageStorageSource() = default;
PageStorageSource::PageStorageSource(const PageStorageSource&) = default;
PageStorageSource& PageStorageSource::operator=(const PageStorageSource&) =
    default;
PageStorageSource::~PageStorageSource() = default;

PageStorageMutation::PageStorageMutation() = default;
PageStorageMutation::PageStorageMutation(PageStorageMutation&&) = default;
PageStorageMutation& PageStorageMutation::operator=(PageStorageMutation&&) =
    default;
PageStorageMutation::~PageStorageMutation() = default;

PageStorageEntries::PageStorageEntries() = default;
PageStorageEntries::PageStorageEntries(PageStorageEntries&&) = default;
PageStorageEntries& PageStorageEntries::operator=(PageStorageEntries&&) =
    default;
PageStorageEntries::~PageStorageEntries() = default;

PageStorageEvent::PageStorageEvent() = default;
PageStorageEvent::PageStorageEvent(const PageStorageEvent&) = default;
PageStorageEvent& PageStorageEvent::operator=(const PageStorageEvent&) =
    default;
PageStorageEvent::PageStorageEvent(PageStorageEvent&&) = default;
PageStorageEvent& PageStorageEvent::operator=(PageStorageEvent&&) = default;
PageStorageEvent::~PageStorageEvent() = default;

PageResponseBody::PageResponseBody() = default;
PageResponseBody::PageResponseBody(PageResponseBody&&) = default;
PageResponseBody& PageResponseBody::operator=(PageResponseBody&&) = default;
PageResponseBody::~PageResponseBody() = default;

PageResponseEnded::PageResponseEnded() = default;
PageResponseEnded::PageResponseEnded(const PageResponseEnded&) = default;
PageResponseEnded::PageResponseEnded(PageResponseEnded&&) = default;
PageResponseEnded& PageResponseEnded::operator=(const PageResponseEnded&) =
    default;
PageResponseEnded& PageResponseEnded::operator=(PageResponseEnded&&) = default;
PageResponseEnded::~PageResponseEnded() = default;

PageUserAgentData::PageUserAgentData() = default;
PageUserAgentData::PageUserAgentData(const PageUserAgentData&) = default;
PageUserAgentData& PageUserAgentData::operator=(const PageUserAgentData&) =
    default;
PageUserAgentData::~PageUserAgentData() = default;

PageNavigator::PageNavigator() = default;
PageNavigator::PageNavigator(const PageNavigator&) = default;
PageNavigator& PageNavigator::operator=(const PageNavigator&) = default;
PageNavigator::~PageNavigator() = default;
DeprecatedUnload::DeprecatedUnload() = default;
DeprecatedUnload::DeprecatedUnload(const DeprecatedUnload&) = default;
DeprecatedUnload& DeprecatedUnload::operator=(const DeprecatedUnload&) =
    default;
DeprecatedUnload::~DeprecatedUnload() = default;

PageFeatures::PageFeatures() = default;
PageFeatures::PageFeatures(const PageFeatures&) = default;
PageFeatures& PageFeatures::operator=(const PageFeatures&) = default;
PageFeatures::~PageFeatures() = default;

PageGpu::PageGpu() = default;
PageGpu::PageGpu(const PageGpu&) = default;
PageGpu& PageGpu::operator=(const PageGpu&) = default;
PageGpu::~PageGpu() = default;

PageStart::PageStart() = default;
PageStart::PageStart(const PageStart&) = default;
PageStart& PageStart::operator=(const PageStart&) = default;
PageStart::~PageStart() = default;

PageEvaluated::PageEvaluated() = default;
PageEvaluated::PageEvaluated(PageEvaluated&&) = default;
PageEvaluated& PageEvaluated::operator=(PageEvaluated&&) = default;
PageEvaluated::~PageEvaluated() = default;

PageConsoleMessage::PageConsoleMessage() = default;
PageConsoleMessage::PageConsoleMessage(PageConsoleMessage&&) = default;
PageConsoleMessage& PageConsoleMessage::operator=(PageConsoleMessage&&) =
    default;
PageConsoleMessage::~PageConsoleMessage() = default;

PageWorkerStarted::PageWorkerStarted() = default;
PageWorkerStarted::PageWorkerStarted(PageWorkerStarted&&) = default;
PageWorkerStarted& PageWorkerStarted::operator=(PageWorkerStarted&&) = default;
PageWorkerStarted::~PageWorkerStarted() = default;

FrameFromPage::FrameFromPage() = default;
FrameFromPage::FrameFromPage(FrameFromPage&&) = default;
FrameFromPage& FrameFromPage::operator=(FrameFromPage&&) = default;
FrameFromPage::~FrameFromPage() = default;

FrameFromSession::FrameFromSession() = default;
FrameFromSession::FrameFromSession(FrameFromSession&&) = default;
FrameFromSession& FrameFromSession::operator=(FrameFromSession&&) = default;
FrameFromSession::~FrameFromSession() = default;

std::string EncodeFrame(PageMessage type, std::string_view payload) {
  CHECK_LE(payload.size(), kMaxPayloadSize);
  return base::StrCat({EncodeUint32(static_cast<uint32_t>(payload.size())),
                       EncodeUint32(static_cast<uint32_t>(type)), payload});
}

std::string EncodeHello() {
  return EncodeFrame(PageMessage::kHello, EncodeUint32(kPageProtocolVersion));
}

std::optional<std::string> HelloRefusal(uint32_t version,
                                        std::string_view sender,
                                        std::string_view receiver) {
  if (version == kPageProtocolVersion) {
    return std::nullopt;
  }
  return base::StrCat({sender, " speaks version ", VersionText(version),
                       " of the messages, and ", receiver, " speaks ",
                       VersionText(kPageProtocolVersion)});
}

std::string EncodeStart(const PageStart& start) {
  base::DictValue dict;
  for (const StartName& name : kStartNames) {
    dict.Set(name.key, start.*name.field);
  }
  for (const StartNumber& number : kStartNumbers) {
    dict.Set(number.key, start.*number.field);
  }
  dict.Set(kWindowStateKey, start.window_state == WindowState::kMaximised
                                ? kMaximised
                                : kNormal);
  dict.Set(kInvertedColorsKey,
           start.inverted_colors ? kInverted : kNotInverted);
  for (const StartSetting& setting : StartSettings()) {
    dict.Set(setting.key, start.*setting.field);
  }
  dict.Set(kMemoryKey, start.memory);
  dict.Set(kScaleKey, start.scale);
  dict.Set(kNavigatorKey, WriteNavigator(start.navigator));
  dict.Set(kConnectionKey,
           base::DictValue()
               .Set("rtt", static_cast<int>(start.connection.rtt))
               .Set("downlink", start.connection.downlink));
  base::DictValue features;
  for (const FeatureList& list : kFeatureLists) {
    base::ListValue items;
    for (const std::string& item : start.features.*list.field) {
      items.Append(item);
    }
    features.Set(list.key, std::move(items));
  }
  features.Set(kDeprecatedUnloadKey,
               WriteDeprecatedUnload(start.features.deprecated_unload));
  dict.Set(kFeaturesKey, std::move(features));
  dict.Set(kMediaDevicesKey,
           base::DictValue()
               .Set(kAudioInputKey, start.media_devices.audio_input)
               .Set(kVideoInputKey, start.media_devices.video_input)
               .Set(kAudioOutputKey, start.media_devices.audio_output));
  dict.Set(kGpuKey, WriteGpu(start.gpu));
  if (start.allow_popups) {
    dict.Set(kAllowPopupsKey, true);
  }
  dict.Set(kWindowsFontsKey, start.windows_fonts);
  return EncodeFrame(PageMessage::kStart, *base::WriteJson(dict));
}

base::expected<PageStart, std::string> ReadStart(const base::DictValue& dict) {
  for (const auto [key, value] : dict) {
    if (!IsStartKey(key)) {
      return base::unexpected(
          base::StrCat({"a start with the unknown key \"", key, "\""}));
    }
  }
  PageStart start;
  for (const StartName& name : kStartNames) {
    const std::string* const value = dict.FindString(name.key);
    if (!value || !IsName(*value)) {
      return base::unexpected(NotA(name.key, "a name"));
    }
    start.*name.field = *value;
  }
  if (std::ranges::find(kContrastThemes, start.contrast_theme) ==
      kContrastThemes.end()) {
    return base::unexpected(NotA(kContrastThemeKey, "a contrast theme"));
  }
  for (const StartNumber& number : kStartNumbers) {
    const std::optional<int> value = dict.FindInt(number.key);
    if (!value || *value < number.least || *value > number.most) {
      return base::unexpected(NotA(
          number.key, base::StrCat({"a whole number from ",
                                    base::NumberToString(number.least), " to ",
                                    base::NumberToString(number.most)})));
    }
    start.*number.field = *value;
  }
  const std::string* const window_state = dict.FindString(kWindowStateKey);
  if (!window_state ||
      (*window_state != kMaximised && *window_state != kNormal)) {
    return base::unexpected(
        NotA(kWindowStateKey, "\"maximised\" or \"normal\""));
  }
  start.window_state = *window_state == kMaximised ? WindowState::kMaximised
                                                   : WindowState::kNormal;
  const std::string* const inverted = dict.FindString(kInvertedColorsKey);
  if (!inverted || (*inverted != kInverted && *inverted != kNotInverted)) {
    return base::unexpected(
        NotA(kInvertedColorsKey, "\"none\" or \"inverted\""));
  }
  start.inverted_colors = *inverted == kInverted;
  for (const StartSetting& setting : StartSettings()) {
    const std::string* const value = dict.FindString(setting.key);
    if (!value ||
        std::ranges::find(setting.values, *value) == setting.values.end()) {
      std::string values;
      for (const std::string_view allowed : setting.values) {
        base::StrAppend(&values,
                        {values.empty() ? "" : ", ", "\"", allowed, "\""});
      }
      return base::unexpected(
          NotA(setting.key, base::StrCat({"one of ", values})));
    }
    start.*setting.field = *value;
  }
  const std::optional<int> memory = dict.FindInt(kMemoryKey);
  if (!memory ||
      std::ranges::find(kMemorySizes, *memory) == kMemorySizes.end()) {
    return base::unexpected(NotA(kMemoryKey, "2, 4, 8, 16 or 32"));
  }
  start.memory = *memory;
  // A whole number in JSON reads as an int, which FindDouble() takes too.
  const std::optional<double> scale = dict.FindDouble(kScaleKey);
  if (!scale || !(*scale >= kLeastScale && *scale <= kMostScale)) {
    return base::unexpected(NotA(kScaleKey, "a number from 1 to 5"));
  }
  start.scale = *scale;
  std::optional<PageNavigator> navigator =
      ReadNavigator(dict.FindDict(kNavigatorKey));
  if (!navigator) {
    return base::unexpected(NotA(
        kNavigatorKey, "a user agent, a platform, languages and their data"));
  }
  start.navigator = *std::move(navigator);
  const base::DictValue* const features = dict.FindDict(kFeaturesKey);
  if (!features) {
    return base::unexpected(NotA(kFeaturesKey, "an object"));
  }
  base::expected<PageFeatures, std::string> read = ReadFeatures(*features);
  if (!read.has_value()) {
    return base::unexpected(std::move(read).error());
  }
  start.features = *std::move(read);
  const base::DictValue* const devices = dict.FindDict(kMediaDevicesKey);
  const std::optional<bool> audio_input =
      devices ? devices->FindBool(kAudioInputKey) : std::nullopt;
  const std::optional<bool> video_input =
      devices ? devices->FindBool(kVideoInputKey) : std::nullopt;
  const std::optional<bool> audio_output =
      devices ? devices->FindBool(kAudioOutputKey) : std::nullopt;
  if (!devices || devices->size() != 3u || !audio_input || !video_input ||
      !audio_output) {
    return base::unexpected(NotA(
        kMediaDevicesKey,
        "whether there is an audio input, a video input and an audio output"));
  }
  start.media_devices = {.audio_input = *audio_input,
                         .video_input = *video_input,
                         .audio_output = *audio_output};
  std::optional<PageGpu> gpu = ReadGpu(dict.FindDict(kGpuKey));
  if (!gpu) {
    return base::unexpected(
        NotA(kGpuKey,
             "a GPU's vendor, renderer, vertex uniform vectors, samples and "
             "video formats"));
  }
  start.gpu = *std::move(gpu);
  if (const base::Value* const allow_popups = dict.Find(kAllowPopupsKey)) {
    if (!allow_popups->is_bool() || !allow_popups->GetBool()) {
      return base::unexpected(NotA(kAllowPopupsKey, "true"));
    }
    start.allow_popups = true;
  }
  return start;
}

std::string EncodeEvaluate(uint64_t call,
                           uint64_t window,
                           std::string_view script) {
  CHECK_LE(script.size(), kMaxScriptSize);
  return EncodeFrame(
      PageMessage::kEvaluate,
      base::StrCat({EncodeUint64(call), EncodeUint64(window), script}));
}

std::string EncodeEvaluated(const PageEvaluated& evaluated) {
  CHECK_LE(evaluated.text.size(), kMaxEvaluatedTextSize);
  const char outcome =
      static_cast<char>(evaluated.failed ? kFailed : kHasResult);
  return EncodeFrame(
      PageMessage::kEvaluated,
      base::StrCat({EncodeUint64(evaluated.call), std::string_view(&outcome, 1),
                    evaluated.text}));
}

std::string EncodeConsole(const PageConsoleMessage& message) {
  CHECK_LE(message.text.size(), kMaxConsoleTextSize);
  const char level = static_cast<char>(message.level);
  return EncodeFrame(PageMessage::kConsole,
                     base::StrCat({std::string_view(&level, 1), message.text}));
}

std::string EncodeUncaughtError(std::string_view text) {
  return EncodeFrame(PageMessage::kUncaughtError, text);
}

std::string EncodeKnownGap(std::string_view name) {
  return EncodeFrame(PageMessage::kKnownGap, name);
}

std::string EncodeRequest(uint64_t document, const PageRequest& request) {
  const char fixed[] = {
      static_cast<char>(request.kind),
      static_cast<char>((request.force_preflight ? kForcePreflightFlag : 0) |
                        (request.user_activation ? kUserActivationFlag : 0) |
                        (request.reload ? kReloadFlag : 0) |
                        (request.keepalive ? kKeepaliveFlag : 0) |
                        (request.synchronous ? kSynchronousFlag : 0) |
                        (request.no_referrer ? kNoReferrerFlag : 0) |
                        (request.streams_body ? kStreamsBodyFlag : 0) |
                        (request.deferred ? kDeferredFlag : 0)),
      static_cast<char>(request.mode),
      static_cast<char>(request.credentials),
      static_cast<char>(request.referrer_policy),
      static_cast<char>(request.priority),
      static_cast<char>(request.incremental),
      static_cast<char>(request.cache_mode),
      static_cast<char>(request.redirect_mode),
      static_cast<char>(request.allows_stale ? kAllowsStaleFlag : 0),
  };
  const char has_body = !request.body ? 0 : request.reports_upload ? 2 : 1;
  const char form_submission = request.form_submission ? 1 : 0;
  const char upgrade_if_insecure = request.upgrade_if_insecure ? 1 : 0;
  const char ping_from = request.ping_from ? 1 : 0;
  const char link_preload = request.link_preload ? 1 : 0;
  return EncodeDocumentFrame(
      PageMessage::kRequest, document,
      base::StrCat(
          {EncodeUint64(request.number), std::string_view(fixed, sizeof(fixed)),
           EncodeUint64(request.target), EncodeSized(request.url),
           EncodeSized(request.method), EncodeSized(request.headers),
           EncodeSized(request.referrer),
           EncodeExpectedPublicKeys(request.expected_public_keys),
           std::string_view(&form_submission, 1),
           EncodeSized(request.source_url), EncodeUint32(request.source_line),
           EncodeUint32(request.source_column),
           std::string_view(&upgrade_if_insecure, 1),
           std::string_view(&ping_from, 1), std::string_view(&link_preload, 1),
           std::string_view(&has_body, 1), request.body.value_or("")}));
}

std::string EncodeCancel(uint64_t number) {
  return EncodeFrame(PageMessage::kCancel, EncodeUint64(number));
}

std::string EncodeSendDeferredRequest(uint64_t number) {
  return EncodeFrame(PageMessage::kSendDeferredRequest, EncodeUint64(number));
}

std::string EncodeRequestPriority(const PageRequestPriority& priority) {
  const char value = static_cast<char>(priority.priority);
  return EncodeFrame(PageMessage::kRequestPriority,
                     base::StrCat({EncodeUint64(priority.number),
                                   std::string_view(&value, 1)}));
}

std::string EncodeCredit(const PageCredit& credit) {
  return EncodeFrame(
      PageMessage::kCredit,
      base::StrCat({EncodeUint64(credit.number), EncodeUint32(credit.bytes)}));
}

std::string EncodeIsolation(const PageIsolation& isolation) {
  const std::array<char, 4> values = {
      static_cast<char>(isolation.isolation),
      static_cast<char>(isolation.embedder_policy),
      static_cast<char>(isolation.opener_policy),
      static_cast<char>(isolation.flags)};
  return EncodeFrame(
      PageMessage::kIsolation,
      base::StrCat({EncodeUint64(isolation.navigation),
                    std::string_view(values.data(), values.size())}));
}

std::string EncodeAgentClusterRequest(const PageAgentClusterRequest& request) {
  const char value =
      static_cast<char>(static_cast<uint8_t>(request.requested) |
                        (request.refused_after_frame_host_picked ? 4 : 0));
  return EncodeFrame(PageMessage::kAgentClusterRequest,
                     base::StrCat({EncodeUint64(request.navigation),
                                   std::string_view(&value, 1), request.url}));
}

std::string EncodeRedirect(const PageRedirect& redirect) {
  const char upgraded = redirect.insecure_scheme_was_upgraded ? 1 : 0;
  return EncodeFrame(PageMessage::kRedirect,
                     base::StrCat({EncodeUint64(redirect.number),
                                   std::string_view(&upgraded, 1),
                                   std::string_view(redirect.new_url)}));
}

std::string EncodeFollowRedirect(uint64_t number) {
  return EncodeFrame(PageMessage::kFollowRedirect, EncodeUint64(number));
}

std::string EncodePolicyAdded(uint64_t document, std::string_view content) {
  return EncodeDocumentFrame(PageMessage::kPolicyAdded, document, content);
}

std::string EncodeViolation(const PageViolation& violation) {
  const char report_only = violation.report_only ? 1 : 0;
  return EncodeFrame(
      PageMessage::kViolation,
      base::StrCat(
          {EncodeUint64(violation.document), std::string_view(&report_only, 1),
           EncodeSized(violation.directive),
           EncodeSized(violation.effective_directive),
           EncodeSized(violation.console_message),
           EncodeSized(violation.blocked_url), EncodeSized(violation.header),
           EncodeSized(violation.source_url),
           EncodeUint32(violation.source_line),
           EncodeUint32(violation.source_column)}));
}

bool ViolationFits(const PageViolation& violation) {
  // The document, the byte, six sizes, the line and the column.
  constexpr size_t kFixed = 8 + 1 + 6 * 4 + 4 + 4;
  const size_t parts =
      violation.directive.size() + violation.effective_directive.size() +
      violation.console_message.size() + violation.blocked_url.size() +
      violation.header.size() + violation.source_url.size();
  return parts <= kMaxPayloadSize - kFixed;
}

bool MixedContentFits(const PageMixedContent& found) {
  // The two documents, the navigation, the flags, four sizes, the line and
  // the column.
  constexpr size_t kFixed = 8 + 8 + 8 + 1 + 4 * 4 + 4 + 4;
  const size_t parts =
      found.mixed_content_url.size() + found.url_before_redirects.size() +
      found.source_url.size() + found.mixed_content_document_url.size();
  return parts <= kMaxPayloadSize - kFixed;
}

std::string EncodeMixedContentFound(const PageMixedContent& found) {
  const char flags =
      static_cast<char>((found.allowed ? kMixedContentAllowed : 0) |
                        (found.had_redirect ? kMixedContentHadRedirect : 0));
  return EncodeFrame(
      PageMessage::kMixedContentFound,
      base::StrCat({EncodeUint64(found.document),
                    EncodeUint64(found.mixed_content_document),
                    EncodeUint64(found.navigation), std::string_view(&flags, 1),
                    EncodeSized(found.mixed_content_url),
                    EncodeSized(found.url_before_redirects),
                    EncodeSized(found.source_url),
                    EncodeSized(found.mixed_content_document_url),
                    EncodeUint32(found.source_line),
                    EncodeUint32(found.source_column)}));
}

std::string EncodePermissionsPolicy(const PagePermissionsPolicy& policy) {
  MessageWriter writer;
  writer.U64(policy.navigation);
  WritePolicyNode(policy.headers.feature_policy, writer);
  WritePolicyNode(policy.headers.permissions_policy, writer);
  writer.Byte(
      policy.expects_no_linked_resources ? kPolicyExpectsNoLinkedResources : 0);
  return EncodeFrame(PageMessage::kPermissionsPolicy, writer.Take());
}

std::string EncodeRequestBodyPart(const PageRequestBodyPart& part) {
  return EncodeFrame(PageMessage::kRequestBodyPart,
                     base::StrCat({EncodeUint64(part.number), part.bytes}));
}

std::string EncodeRequestBodyEnded(const PageRequestBodyEnded& ended) {
  const char errored = ended.errored ? 1 : 0;
  return EncodeFrame(PageMessage::kRequestBodyEnded,
                     base::StrCat({EncodeUint64(ended.number),
                                   std::string_view(&errored, 1)}));
}

std::string EncodeRequestBodyCredit(const PageCredit& credit) {
  return EncodeFrame(
      PageMessage::kRequestBodyCredit,
      base::StrCat({EncodeUint64(credit.number), EncodeUint32(credit.bytes)}));
}

std::string EncodeUploadProgress(const PageUploadProgress& progress) {
  return EncodeFrame(PageMessage::kUploadProgress,
                     base::StrCat({EncodeUint64(progress.number),
                                   EncodeUint64(progress.position),
                                   EncodeUint64(progress.size)}));
}

std::string EncodeCorsError(const PageCorsError& error) {
  const uint8_t bytes[] = {ToByte(error.status.cors_error),
                           ToByte(error.status.resource_address_space),
                           ToByte(error.status.inconsistent_address_space)};
  return EncodeFrame(
      PageMessage::kCorsError,
      base::StrCat({EncodeUint64(error.number), base::as_string_view(bytes)}));
}

std::string EncodeGetLocalNetworkPermissions(
    uint64_t context,
    const PageLocalNetworkQuestion& question) {
  uint8_t asks = kReadsLocalNetworkPermissions;
  if (question.asked_for) {
    CHECK(question.asked_for == network::IPAddressSpace::kLocal ||
          question.asked_for == network::IPAddressSpace::kLoopback);
    asks = question.asked_for == network::IPAddressSpace::kLocal
               ? kAsksForLocalNetwork
               : kAsksForLoopbackNetwork;
  }
  return EncodeDocumentFrame(
      PageMessage::kGetLocalNetworkPermissions, context,
      base::StrCat({EncodeUint64(question.number),
                    std::string(1, static_cast<char>(asks))}));
}

std::string EncodeLocalNetworkPermissions(
    const PageLocalNetworkPermissions& permissions) {
  const char flags = static_cast<char>(
      (permissions.refusals.local_network ? kLocalNetworkRefused : 0) |
      (permissions.refusals.loopback_network ? kLoopbackNetworkRefused : 0));
  return EncodeFrame(PageMessage::kLocalNetworkPermissions,
                     base::StrCat({EncodeUint64(permissions.context),
                                   EncodeUint64(permissions.question),
                                   std::string_view(&flags, 1)}));
}

std::string EncodeUploadProgressTaken(uint64_t number) {
  return EncodeFrame(PageMessage::kUploadProgressTaken, EncodeUint64(number));
}

std::string EncodeGetCookies(uint64_t document, uint64_t question) {
  return EncodeDocumentFrame(PageMessage::kGetCookies, document,
                             EncodeUint64(question));
}

std::string EncodeSetCookie(uint64_t document, std::string_view line) {
  return EncodeDocumentFrame(PageMessage::kSetCookie, document, line);
}

std::string EncodeLoaded(uint64_t document) {
  return EncodeDocumentFrame(PageMessage::kLoaded, document, "");
}

std::string EncodeResponseStarted(const PageResponseStarted& response) {
  const char redirected = response.redirected ? 1 : 0;
  const char cors = response.cors ? 1 : 0;
  const char spdy = response.was_fetched_via_spdy ? 1 : 0;
  const char alpn = response.was_alpn_negotiated ? 1 : 0;
  std::string timing;
  for (int64_t PageLoadTiming::* time : LoadTimingTimes()) {
    timing += EncodeInt64(response.timing.*time);
  }
  const std::array<char, 8> flags = {
      response.timing.socket_reused ? '\1' : '\0',
      response.timing_allow_passed ? '\1' : '\0',
      response.validated ? '\1' : '\0',
      response.cross_origin_redirect ? '\1' : '\0',
      response.restarted_for_critical_ch ? '\1' : '\0',
      response.opaque ? '\1' : '\0',
      response.posted ? '\1' : '\0',
      response.async_revalidation_requested ? '\1' : '\0'};
  return EncodeFrame(
      PageMessage::kResponseStarted,
      base::StrCat(
          {EncodeUint64(response.number),
           EncodeInt32(response.status),
           std::string_view(&redirected, 1),
           std::string_view(&cors, 1),
           std::string_view(&spdy, 1),
           std::string_view(&alpn, 1),
           EncodeUint64(static_cast<uint64_t>(response.navigation_start)),
           EncodeUint32(response.connection.rtt),
           EncodeUint64(base::bit_cast<uint64_t>(response.connection.downlink)),
           timing,
           std::string_view(flags.data(), flags.size()),
           EncodeInt64(response.received_bytes),
           EncodeUint32(response.redirect_count),
           EncodeInt64(response.first_request_start),
           EncodeInt64(response.last_redirect_end),
           EncodeInt64(response.critical_ch_restart),
           EncodeInt64(response.padding),
           EncodeUint32(static_cast<uint32_t>(response.url.size())),
           response.url,
           EncodeUint32(static_cast<uint32_t>(response.status_text.size())),
           response.status_text,
           EncodeUint32(static_cast<uint32_t>(response.connection_info.size())),
           response.connection_info,
           EncodeUint32(
               static_cast<uint32_t>(response.alpn_negotiated_protocol.size())),
           response.alpn_negotiated_protocol,
           EncodeUint32(static_cast<uint32_t>(response.referrer.size())),
           response.referrer,
           EncodeUint32(
               static_cast<uint32_t>(response.sniffed_mime_type.size())),
           response.sniffed_mime_type,
           EncodeUnencodedDigests(response.unencoded_digests),
           response.headers}));
}

std::string EncodeResponseBody(uint64_t number, std::string_view bytes) {
  CHECK_LE(bytes.size(), kBodyWindow);
  return EncodeFrame(PageMessage::kResponseBody,
                     base::StrCat({EncodeUint64(number), bytes}));
}

std::string EncodeResponseEnded(const PageResponseEnded& ended) {
  CHECK_LE(ended.body.size(), kBodyWindow);
  return EncodeFrame(
      PageMessage::kResponseEnded,
      base::StrCat({EncodeUint64(ended.number), EncodeInt32(ended.net_error),
                    EncodeInt64(ended.encoded_body_size),
                    EncodeInt64(ended.received_bytes),
                    EncodeInt64(ended.completion_time), ended.body}));
}

std::string EncodeCookies(uint64_t answer, std::string_view line) {
  return EncodeFrame(PageMessage::kCookies,
                     base::StrCat({EncodeUint64(answer), line}));
}

std::string EncodeCookieStoreGet(uint64_t document,
                                 const PageCookieStoreGet& get) {
  const char all = get.all ? 1 : 0;
  return EncodeDocumentFrame(
      PageMessage::kCookieStoreGet, document,
      base::StrCat(
          {EncodeUint64(get.question), std::string_view(&all, 1), get.name}));
}

std::string EncodeCookieStoreSet(uint64_t document,
                                 const PageCookieStoreSet& set) {
  const char same_site = static_cast<char>(set.same_site);
  const char partitioned = set.partitioned ? 1 : 0;
  return EncodeDocumentFrame(
      PageMessage::kCookieStoreSet, document,
      base::StrCat({EncodeUint64(set.question), EncodeInt64(set.expiry),
                    std::string_view(&same_site, 1),
                    std::string_view(&partitioned, 1), EncodeSized(set.name),
                    EncodeSized(set.value), EncodeSized(set.domain),
                    set.path}));
}

std::string EncodeCookieStoreListen(uint64_t document, uint64_t subscription) {
  return EncodeDocumentFrame(PageMessage::kCookieStoreListen, document,
                             EncodeUint64(subscription));
}

std::string EncodeCookieStoreCookies(const PageCookieStoreCookies& cookies) {
  std::string payload = base::StrCat(
      {EncodeUint64(cookies.question),
       EncodeUint32(static_cast<uint32_t>(cookies.cookies.size()))});
  for (const PageCookie& cookie : cookies.cookies) {
    payload += EncodeCookie(cookie);
  }
  return EncodeFrame(PageMessage::kCookieStoreCookies, payload);
}

std::string EncodeCookieStoreStored(uint64_t answer, bool stored) {
  const char byte = stored ? 1 : 0;
  return EncodeFrame(
      PageMessage::kCookieStoreStored,
      base::StrCat({EncodeUint64(answer), std::string_view(&byte, 1)}));
}

std::string EncodeCookieStoreChange(const PageCookieStoreChange& change) {
  const char deleted = change.deleted ? 1 : 0;
  return EncodeFrame(
      PageMessage::kCookieStoreChange,
      base::StrCat(
          {EncodeUint64(change.document), EncodeUint64(change.subscription),
           std::string_view(&deleted, 1), EncodeCookie(change.cookie)}));
}

bool BroadcastFits(const PageBroadcast& broadcast) {
  return broadcast.name.size() <= kMaxPayloadSize - 13 &&
         broadcast.data.size() <= kMaxPayloadSize - 13 - broadcast.name.size();
}

bool BroadcastReceivedFits(const PageBroadcast& broadcast) {
  // The storage key and the name after their sizes, the byte that says
  // whether it is locked, and the data.
  const size_t fixed = 4 + 4 + 1;
  return broadcast.storage_key.size() <= kMaxPayloadSize - fixed &&
         broadcast.name.size() <=
             kMaxPayloadSize - fixed - broadcast.storage_key.size() &&
         broadcast.data.size() <= kMaxPayloadSize - fixed -
                                      broadcast.storage_key.size() -
                                      broadcast.name.size();
}

namespace {

std::string EncodeBroadcastPayload(const PageBroadcast& broadcast) {
  const char locked = broadcast.locked ? 1 : 0;
  return base::StrCat({EncodeSized(broadcast.name),
                       std::string_view(&locked, 1), broadcast.data});
}

}  // namespace

std::string EncodeBroadcast(uint64_t document, const PageBroadcast& broadcast) {
  return EncodeDocumentFrame(PageMessage::kBroadcast, document,
                             EncodeBroadcastPayload(broadcast));
}

std::string EncodeCacheStorage(uint64_t document,
                               const PageCacheStorageCall& call) {
  return EncodeDocumentFrame(PageMessage::kCacheStorage, document,
                             EncodeCacheStorageCall(call));
}

std::string EncodeIndexedDb(uint64_t document, const PageIndexedDbCall& call) {
  return EncodeDocumentFrame(PageMessage::kIndexedDb, document,
                             EncodeIndexedDbCall(call));
}

std::string EncodeStorageBuckets(uint64_t document,
                                 const PageStorageBucketCall& call) {
  return EncodeDocumentFrame(PageMessage::kStorageBuckets, document,
                             EncodeStorageBucketCall(call));
}

std::string EncodeGetFontTables(const fonts::FaceFile& face) {
  return EncodeFrame(PageMessage::kGetFontTables, EncodeFontQuestion(face));
}

std::string EncodeFontTables(const PageFontTables& answer) {
  return EncodeFrame(PageMessage::kFontTables, EncodeFontAnswer(answer));
}

std::string EncodeInput(const PageInput& input) {
  return EncodeFrame(PageMessage::kInput, EncodeInputPayload(input));
}

std::string EncodeInputPlayed(const PageInputPlayed& played) {
  return EncodeFrame(PageMessage::kInputPlayed,
                     EncodeInputPlayedPayload(played));
}

std::string EncodeLocate(const PageLocate& locate) {
  return EncodeFrame(PageMessage::kLocate, EncodeLocatePayload(locate));
}

std::string EncodeLocated(const PageLocated& located) {
  return EncodeFrame(PageMessage::kLocated, EncodeLocatedPayload(located));
}

std::string EncodeStorageBucketsAnswer(const PageStorageBucketAnswer& answer) {
  return EncodeFrame(PageMessage::kStorageBucketsAnswer,
                     EncodeStorageBucketAnswer(answer));
}

std::string EncodeBroadcastReceived(const PageBroadcast& broadcast) {
  return EncodeFrame(PageMessage::kBroadcastReceived,
                     base::StrCat({EncodeSized(broadcast.storage_key),
                                   EncodeBroadcastPayload(broadcast)}));
}

std::string EncodeDocumentCommitted(const PageDocumentCommitted& committed) {
  const char bytes[] = {
      static_cast<char>(committed.source),
      static_cast<char>(
          (committed.sandboxed_origin ? kSandboxedOriginFlag : 0) |
          (committed.credentialless ? kCredentiallessFlag : 0) |
          (committed.downloads_sandboxed ? kDownloadsSandboxedFlag : 0) |
          (committed.holds_record ? kHoldsRecordFlag : 0) |
          (committed.continues_document_sequence
               ? kContinuesDocumentSequenceFlag
               : 0))};
  std::string payload = base::StrCat({EncodeUint64(committed.document),
                                      std::string_view(bytes, sizeof(bytes)),
                                      EncodeUint64(committed.parent)});
  switch (committed.source) {
    case PageDocumentSource::kInitialEmpty:
      break;
    case PageDocumentSource::kNavigationResponse:
      payload += EncodeUint64(committed.navigation);
      break;
    case PageDocumentSource::kAboutBlank:
      payload += EncodeUint64(committed.initiator);
      payload += EncodeUint64(committed.replaces);
      break;
    case PageDocumentSource::kDataUrl:
    case PageDocumentSource::kBlob:
      payload += EncodeUint64(committed.initiator);
      payload += EncodeUint64(committed.replaces);
      payload += committed.url;
      break;
    case PageDocumentSource::kSrcdoc:
    case PageDocumentSource::kErrorPage:
      payload += EncodeUint64(committed.replaces);
      break;
    case PageDocumentSource::kReplacement:
      payload += EncodeUint64(committed.replaces);
      payload += static_cast<char>(committed.reason);
      payload += committed.url;
      break;
  }
  return EncodeFrame(PageMessage::kDocumentCommitted, payload);
}

std::string EncodeWorkerStarted(const PageWorkerStarted& started) {
  const char source_and_flags[] = {static_cast<char>(started.source),
                                   static_cast<char>(started.module ? 1 : 0)};
  return EncodeFrame(
      PageMessage::kWorkerStarted,
      base::StrCat({EncodeUint64(started.worker), EncodeUint64(started.creator),
                    std::string_view(source_and_flags, 2),
                    EncodeUint64(started.request), started.url}));
}

std::string EncodeContextGone(uint64_t context) {
  return EncodeFrame(PageMessage::kContextGone, EncodeUint64(context));
}

std::string EncodeSameDocumentNavigation(uint64_t document,
                                         std::string_view url) {
  return EncodeDocumentFrame(PageMessage::kSameDocumentNavigation, document,
                             url);
}

std::string EncodeAboutBlankNavigation(uint64_t document,
                                       uint64_t initiator,
                                       PageLocalNavigationKind kind,
                                       uint32_t policy_count,
                                       std::string_view url) {
  DCHECK_EQ(LocalNavigationNamesUrl(kind), !url.empty());
  DCHECK_NE(kind, PageLocalNavigationKind::kTraversal);
  std::string payload = EncodeUint64(initiator);
  payload += static_cast<char>(kind);
  payload += EncodeUint32(policy_count);
  payload += url;
  return EncodeDocumentFrame(PageMessage::kAboutBlankNavigation, document,
                             payload);
}

std::string EncodeLocalTraversal(uint64_t document,
                                 uint64_t record,
                                 std::string_view url,
                                 uint64_t number) {
  DCHECK(!url.empty());
  std::string payload = EncodeUint64(record);
  payload += static_cast<char>(PageLocalNavigationKind::kTraversal);
  payload += EncodeUint32(0);
  payload += url;
  payload += EncodeUint64(number);
  return EncodeDocumentFrame(PageMessage::kAboutBlankNavigation, document,
                             payload);
}

std::string EncodeDocumentOpened(uint64_t document, uint64_t opener) {
  return EncodeDocumentFrame(PageMessage::kDocumentOpened, document,
                             EncodeUint64(opener));
}

std::string EncodeWindowOpened(const PageWindowOpened& opened) {
  const char flags = static_cast<char>(opened.flags);
  return EncodeFrame(
      PageMessage::kWindowOpened,
      base::StrCat({EncodeUint64(opened.window), EncodeUint64(opened.opener),
                    std::string_view(&flags, 1)}));
}

std::string EncodeWindowClosed(uint64_t window) {
  return EncodeFrame(PageMessage::kWindowClosed, EncodeUint64(window));
}

std::string EncodeTraversalRequest(uint64_t document,
                                   const PageTraversalRequest& traversal) {
  const char fixed[2] = {
      static_cast<char>(traversal.same_document_entry ? 1 : 0),
      static_cast<char>(traversal.referrer_policy)};
  return EncodeDocumentFrame(
      PageMessage::kTraversalRequest, document,
      base::StrCat({EncodeUint64(traversal.number),
                    EncodeUint64(traversal.record),
                    EncodeUint64(traversal.stored_document),
                    std::string_view(fixed, 2), traversal.url}));
}

std::string EncodeRecordsReleased(const std::vector<uint64_t>& records) {
  std::string payload;
  for (const uint64_t record : records) {
    payload += EncodeUint64(record);
  }
  return EncodeFrame(PageMessage::kRecordsReleased, payload);
}

std::string EncodeDocumentStored(uint64_t document) {
  return EncodeFrame(PageMessage::kDocumentStored, EncodeUint64(document));
}

std::string EncodeRestore(uint64_t number) {
  return EncodeFrame(PageMessage::kRestore, EncodeUint64(number));
}

std::string EncodeDocumentRestored(uint64_t document) {
  return EncodeFrame(PageMessage::kDocumentRestored, EncodeUint64(document));
}

std::string EncodeDocumentEvicted(uint64_t document) {
  return EncodeFrame(PageMessage::kDocumentEvicted, EncodeUint64(document));
}

std::string EncodeEvictDocument(uint64_t document) {
  return EncodeFrame(PageMessage::kEvictDocument, EncodeUint64(document));
}

std::string EncodeFrameAttributes(uint64_t document,
                                  bool credentialless,
                                  bool downloads_sandboxed,
                                  std::string_view csp_attribute) {
  const char attributes = static_cast<char>(
      (credentialless ? kCredentiallessAttribute : 0) |
      (downloads_sandboxed ? kDownloadsSandboxedAttribute : 0));
  return EncodeDocumentFrame(
      PageMessage::kFrameAttributes, document,
      base::StrCat({std::string_view(&attributes, 1), csp_attribute}));
}

bool NamesDocument(PageMessage type) {
  switch (type) {
    case PageMessage::kSameDocumentNavigation:
    case PageMessage::kAboutBlankNavigation:
    case PageMessage::kDocumentOpened:
    case PageMessage::kTraversalRequest:
    case PageMessage::kRequest:
    case PageMessage::kGetCookies:
    case PageMessage::kSetCookie:
    case PageMessage::kLoaded:
    case PageMessage::kCookieStoreGet:
    case PageMessage::kCookieStoreSet:
    case PageMessage::kCookieStoreListen:
    case PageMessage::kBroadcast:
    case PageMessage::kStorageBind:
    case PageMessage::kCacheStorage:
    case PageMessage::kIndexedDb:
    case PageMessage::kStorageBuckets:
    case PageMessage::kNetworkHint:
    case PageMessage::kFrameAttributes:
    case PageMessage::kPolicyAdded:
    case PageMessage::kGetLocalNetworkPermissions:
      return true;
    default:
      return false;
  }
}

std::string EncodeStorageBind(uint64_t document, const PageStorageBind& bind) {
  const char kind = static_cast<char>(bind.kind);
  return EncodeDocumentFrame(
      PageMessage::kStorageBind, document,
      base::StrCat({EncodeUint64(bind.area), std::string_view(&kind, 1),
                    EncodeUint64(bind.observer)}));
}

std::string EncodeStorageGetAll(const PageStorageGetAll& get_all) {
  return EncodeFrame(PageMessage::kStorageGetAll,
                     base::StrCat({EncodeUint64(get_all.area),
                                   EncodeUint64(get_all.observer)}));
}

bool StorageMutationFits(const PageStorageMutation& mutation) {
  // The area, the observer, the token and three sizes.
  constexpr size_t kFixed = 8 + 8 + 16 + 4 + 4;
  return mutation.source.page_url.size() <= kMaxPayloadSize - kFixed &&
         mutation.key.size() <=
             kMaxPayloadSize - kFixed - mutation.source.page_url.size() &&
         mutation.value.size() <= kMaxPayloadSize - kFixed -
                                      mutation.source.page_url.size() -
                                      mutation.key.size();
}

std::string EncodeStorageMutation(PageMessage type,
                                  const PageStorageMutation& mutation) {
  switch (type) {
    case PageMessage::kStoragePut:
      return EncodeFrame(
          type, base::StrCat({EncodeUint64(mutation.area),
                              EncodeStorageSource(mutation.source),
                              EncodeSized(mutation.key), mutation.value}));
    case PageMessage::kStorageDelete:
      return EncodeFrame(
          type,
          base::StrCat({EncodeUint64(mutation.area),
                        EncodeStorageSource(mutation.source), mutation.key}));
    case PageMessage::kStorageDeleteAll:
      return EncodeFrame(type,
                         base::StrCat({EncodeUint64(mutation.area),
                                       EncodeUint64(mutation.observer),
                                       EncodeStorageSource(mutation.source)}));
    default:
      NOTREACHED();
  }
}

std::string EncodeStorageUnbind(uint64_t area) {
  return EncodeFrame(PageMessage::kStorageUnbind, EncodeUint64(area));
}

std::string EncodeNetworkHint(uint64_t document, const PageNetworkHint& hint) {
  const char type_and_credentials[] = {
      static_cast<char>(hint.type),
      static_cast<char>(hint.allow_credentials ? 1 : 0)};
  return EncodeDocumentFrame(
      PageMessage::kNetworkHint, document,
      base::StrCat({std::string_view(type_and_credentials, 2), hint.url}));
}

std::vector<std::string> EncodeStorageEntries(
    uint64_t area,
    const std::vector<std::pair<std::string, std::string>>& entries) {
  // The area and the byte that says whether the frame is the last.
  constexpr size_t kFixed = 9;
  std::vector<std::string> frames;
  std::string payload;
  for (const auto& [key, value] : entries) {
    if (key.size() + value.size() > kMaxPayloadSize - kFixed - 8) {
      continue;
    }
    const size_t size = 8 + key.size() + value.size();
    if (payload.size() + size > kMaxPayloadSize - kFixed) {
      frames.push_back(
          EncodeFrame(PageMessage::kStorageEntries,
                      base::StrCat({EncodeUint64(area),
                                    std::string_view("\0", 1), payload})));
      payload.clear();
    }
    base::StrAppend(&payload, {EncodeSized(key), EncodeSized(value)});
  }
  frames.push_back(EncodeFrame(
      PageMessage::kStorageEntries,
      base::StrCat({EncodeUint64(area), std::string_view("\1", 1), payload})));
  return frames;
}

namespace {

// The payload of an event, as one frame of its type holds it.
std::string StorageEventPayload(PageMessage type,
                                const PageStorageEvent& event) {
  const std::string old_value =
      event.old_value
          ? base::StrCat({std::string_view("\1", 1), *event.old_value})
          : std::string(1, '\0');
  switch (type) {
    case PageMessage::kStorageKeyChanged:
      return base::StrCat(
          {EncodeUint64(event.observer), EncodeStorageSource(event.source),
           EncodeSized(event.key), EncodeSized(event.new_value), old_value});
    case PageMessage::kStorageKeyChangeFailed:
      return base::StrCat({EncodeUint64(event.observer),
                           EncodeStorageSource(event.source), event.key});
    case PageMessage::kStorageKeyDeleted:
      return base::StrCat({EncodeUint64(event.observer),
                           EncodeStorageSource(event.source),
                           EncodeSized(event.key), old_value});
    case PageMessage::kStorageAllDeleted: {
      const char was_nonempty = event.was_nonempty ? 1 : 0;
      return base::StrCat({EncodeUint64(event.observer),
                           std::string_view(&was_nonempty, 1),
                           EncodeStorageSource(event.source)});
    }
    default:
      NOTREACHED();
  }
}

}  // namespace

bool StorageEventFits(const PageStorageEvent& event) {
  // The observer, the token, four sizes and a byte.
  constexpr size_t kFixed = 8 + 16 + 4 + 4 + 4 + 1;
  const size_t size = event.source.page_url.size() + event.key.size() +
                      event.new_value.size() +
                      (event.old_value ? event.old_value->size() : 0);
  return size <= kMaxStorageEventSize - kFixed;
}

std::vector<std::string> EncodeStorageEvent(PageMessage type,
                                            const PageStorageEvent& event) {
  const std::string payload = StorageEventPayload(type, event);
  std::string_view rest = payload;
  std::vector<std::string> frames;
  while (rest.size() > kMaxPayloadSize) {
    frames.push_back(EncodeFrame(PageMessage::kStoragePart,
                                 rest.substr(0, kMaxPayloadSize)));
    rest.remove_prefix(kMaxPayloadSize);
  }
  frames.push_back(EncodeFrame(type, rest));
  return frames;
}

base::expected<FrameFromPage, std::string> ReadFrameFromPage(
    uint32_t type,
    std::string payload) {
  if (!IsKnown(type)) {
    return base::unexpected(UnknownType(type));
  }
  FrameFromPage frame;
  frame.type = static_cast<PageMessage>(type);
  if (NamesDocument(frame.type)) {
    if (payload.size() < 8) {
      return base::unexpected(base::StrCat(
          {"message type ", base::NumberToString(type), " names no document"}));
    }
    frame.document = DecodeUint64(payload);
    if (frame.document == kNoDocument) {
      return base::unexpected(base::StrCat(
          {"message type ", base::NumberToString(type), " names document 0"}));
    }
    payload.erase(0, 8);
  }
  switch (frame.type) {
    case PageMessage::kHello: {
      base::expected<uint32_t, std::string> version = ReadHello(payload);
      if (!version.has_value()) {
        return base::unexpected(std::move(version).error());
      }
      frame.version = *version;
      return frame;
    }
    case PageMessage::kRefused: {
      base::expected<std::string, std::string> reason =
          ReadRefused(std::move(payload));
      if (!reason.has_value()) {
        return base::unexpected(std::move(reason).error());
      }
      frame.reason = *std::move(reason);
      return frame;
    }
    case PageMessage::kEvaluated: {
      if (payload.size() < 9) {
        return base::unexpected(WrongSize("result", payload.size()));
      }
      const std::string_view bytes = payload;
      const uint8_t outcome = static_cast<uint8_t>(bytes[8]);
      if (outcome != kHasResult && outcome != kFailed) {
        return base::unexpected(base::StrCat(
            {"a result with the outcome ", base::NumberToString(outcome)}));
      }
      if (!IsText(bytes.substr(9))) {
        return base::unexpected("a result that is not UTF-8");
      }
      frame.evaluated.call = DecodeUint64(bytes.substr(0, 8));
      frame.evaluated.failed = outcome == kFailed;
      frame.evaluated.text = payload.substr(9);
      return frame;
    }
    case PageMessage::kConsole: {
      if (payload.empty()) {
        return base::unexpected(WrongSize("console message", payload.size()));
      }
      const std::string_view bytes = payload;
      const uint8_t level = static_cast<uint8_t>(bytes[0]);
      if (!IsConsoleLevel(level)) {
        return base::unexpected(base::StrCat(
            {"a console message of level ", base::NumberToString(level)}));
      }
      if (!IsText(bytes.substr(1))) {
        return base::unexpected("a console message that is not UTF-8");
      }
      frame.console.level = static_cast<ConsoleLevel>(level);
      frame.console.text = payload.substr(1);
      return frame;
    }
    case PageMessage::kUncaughtError:
      if (!IsText(payload)) {
        return base::unexpected("an uncaught error that is not UTF-8");
      }
      frame.uncaught_error = std::move(payload);
      return frame;
    case PageMessage::kRequest: {
      base::expected<PageRequest, std::string> request = ReadRequest(payload);
      if (!request.has_value()) {
        return base::unexpected(std::move(request).error());
      }
      frame.request = *std::move(request);
      return frame;
    }
    case PageMessage::kCredit: {
      base::expected<PageCredit, std::string> credit = ReadCredit(payload);
      if (!credit.has_value()) {
        return base::unexpected(std::move(credit).error());
      }
      frame.credit = *credit;
      return frame;
    }
    case PageMessage::kGetCookies:
      if (payload.size() != 8) {
        return base::unexpected(
            WrongSize("question for cookies", payload.size()));
      }
      frame.cookies_question = DecodeUint64(payload);
      return frame;
    case PageMessage::kSetCookie:
      if (!IsText(payload)) {
        return base::unexpected("a cookie that is not UTF-8");
      }
      frame.cookie_line = std::move(payload);
      return frame;
    case PageMessage::kLoaded:
      if (!payload.empty()) {
        return base::unexpected(WrongSize("load", payload.size()));
      }
      return frame;
    case PageMessage::kCancel:
      if (payload.size() != 8) {
        return base::unexpected(WrongSize("cancel", payload.size()));
      }
      frame.cancelled = DecodeUint64(payload);
      return frame;
    case PageMessage::kSendDeferredRequest:
      if (payload.size() != 8) {
        return base::unexpected(
            WrongSize("send of a deferred request", payload.size()));
      }
      frame.deferred_to_send = DecodeUint64(payload);
      return frame;
    case PageMessage::kRequestPriority:
      if (payload.size() != 9) {
        return base::unexpected(
            WrongSize("priority of a request", payload.size()));
      }
      frame.request_priority.number = DecodeUint64(payload);
      frame.request_priority.priority = static_cast<uint8_t>(payload[8]);
      if (frame.request_priority.priority < kFirstRaisedPriority ||
          frame.request_priority.priority > kLastPriority) {
        return base::unexpected("a priority of a request out of range");
      }
      return frame;
    case PageMessage::kFollowRedirect:
      if (payload.size() != 8) {
        return base::unexpected(
            WrongSize("follow of a redirect", payload.size()));
      }
      frame.redirect_followed = DecodeUint64(payload);
      return frame;
    case PageMessage::kPolicyAdded:
      if (!IsText(payload)) {
        return base::unexpected("a policy that is not UTF-8");
      }
      frame.policy_added = std::move(payload);
      return frame;
    case PageMessage::kKnownGap:
      if (!IsText(payload)) {
        return base::unexpected("a Known Gap that is not UTF-8");
      }
      frame.known_gap = std::move(payload);
      return frame;
    case PageMessage::kCookieStoreGet: {
      base::expected<PageCookieStoreGet, std::string> get =
          ReadCookieStoreGet(payload);
      if (!get.has_value()) {
        return base::unexpected(std::move(get).error());
      }
      frame.cookie_store_get = *std::move(get);
      return frame;
    }
    case PageMessage::kCookieStoreSet: {
      base::expected<PageCookieStoreSet, std::string> set =
          ReadCookieStoreSet(payload);
      if (!set.has_value()) {
        return base::unexpected(std::move(set).error());
      }
      frame.cookie_store_set = *std::move(set);
      return frame;
    }
    case PageMessage::kCookieStoreListen:
      if (payload.size() != 8) {
        return base::unexpected("a CookieStore's listening that is not valid");
      }
      frame.cookie_store_subscription = DecodeUint64(payload);
      return frame;
    case PageMessage::kBroadcast: {
      base::expected<PageBroadcast, std::string> broadcast =
          ReadBroadcast(payload);
      if (!broadcast.has_value()) {
        return base::unexpected(std::move(broadcast).error());
      }
      frame.broadcast = *std::move(broadcast);
      return frame;
    }
    case PageMessage::kCacheStorage: {
      base::expected<PageCacheStorageCall, std::string> call =
          ReadCacheStorageCall(payload);
      if (!call.has_value()) {
        return base::unexpected(std::move(call).error());
      }
      frame.cache_storage_call = *std::move(call);
      return frame;
    }
    case PageMessage::kIndexedDb: {
      base::expected<PageIndexedDbCall, std::string> call =
          ReadIndexedDbCall(payload);
      if (!call.has_value()) {
        return base::unexpected(std::move(call).error());
      }
      frame.indexed_db_call = *std::move(call);
      return frame;
    }
    case PageMessage::kStorageBuckets: {
      base::expected<PageStorageBucketCall, std::string> call =
          ReadStorageBucketCall(payload);
      if (!call.has_value()) {
        return base::unexpected(std::move(call).error());
      }
      frame.storage_bucket_call = *std::move(call);
      return frame;
    }
    case PageMessage::kGetLocalNetworkPermissions: {
      base::expected<PageLocalNetworkQuestion, std::string> question =
          ReadLocalNetworkQuestion(payload);
      if (!question.has_value()) {
        return base::unexpected(std::move(question).error());
      }
      frame.local_network_question = *question;
      return frame;
    }
    case PageMessage::kGetFontTables: {
      base::expected<fonts::FaceFile, std::string> face =
          ReadFontQuestion(payload);
      if (!face.has_value()) {
        return base::unexpected(std::move(face).error());
      }
      frame.font_face = *face;
      return frame;
    }
    case PageMessage::kInputPlayed: {
      base::expected<PageInputPlayed, std::string> played =
          ReadInputPlayedPayload(payload);
      if (!played.has_value()) {
        return base::unexpected(std::move(played).error());
      }
      frame.input_played = *std::move(played);
      return frame;
    }
    case PageMessage::kLocated: {
      base::expected<PageLocated, std::string> located =
          ReadLocatedPayload(payload);
      if (!located.has_value()) {
        return base::unexpected(std::move(located).error());
      }
      frame.located = *std::move(located);
      return frame;
    }
    case PageMessage::kRequestBodyPart: {
      base::expected<PageRequestBodyPart, std::string> part =
          ReadRequestBodyPart(std::move(payload));
      if (!part.has_value()) {
        return base::unexpected(std::move(part).error());
      }
      frame.request_body_part = *std::move(part);
      return frame;
    }
    case PageMessage::kRequestBodyEnded: {
      base::expected<PageRequestBodyEnded, std::string> ended =
          ReadRequestBodyEnded(payload);
      if (!ended.has_value()) {
        return base::unexpected(std::move(ended).error());
      }
      frame.request_body_ended = *ended;
      return frame;
    }
    case PageMessage::kUploadProgressTaken:
      if (payload.size() != 8) {
        return base::unexpected(
            WrongSize("report of upload progress taken", payload.size()));
      }
      frame.upload_progress_taken = DecodeUint64(payload);
      return frame;
    case PageMessage::kDocumentCommitted: {
      base::expected<PageDocumentCommitted, std::string> committed =
          ReadDocumentCommitted(payload);
      if (!committed.has_value()) {
        return base::unexpected(std::move(committed).error());
      }
      frame.committed = *committed;
      return frame;
    }
    case PageMessage::kWorkerStarted: {
      base::expected<PageWorkerStarted, std::string> started =
          ReadWorkerStarted(std::move(payload));
      if (!started.has_value()) {
        return base::unexpected(std::move(started).error());
      }
      frame.worker_started = *std::move(started);
      return frame;
    }
    case PageMessage::kContextGone:
      if (payload.size() != 8) {
        return base::unexpected(WrongSize("context gone", payload.size()));
      }
      frame.gone_context = DecodeUint64(payload);
      if (frame.gone_context == kNoDocument) {
        return base::unexpected("a context numbered 0");
      }
      return frame;
    case PageMessage::kSameDocumentNavigation:
      if (!IsText(payload)) {
        return base::unexpected("a same-document URL that is not UTF-8");
      }
      frame.same_document_url = std::move(payload);
      return frame;
    case PageMessage::kAboutBlankNavigation: {
      if (payload.size() < 13) {
        return base::unexpected(
            WrongSize("about:blank navigation", payload.size()));
      }
      frame.about_blank_initiator = DecodeUint64(payload.substr(0, 8));
      const uint8_t kind = static_cast<uint8_t>(payload[8]);
      if (kind > static_cast<uint8_t>(PageLocalNavigationKind::kTraversal)) {
        return base::unexpected("a local navigation of no kind");
      }
      frame.local_navigation_kind = static_cast<PageLocalNavigationKind>(kind);
      // One that ended names no initiator, and any other one.
      if (LocalNavigationEnded(frame.local_navigation_kind) !=
          (frame.about_blank_initiator == kNoDocument)) {
        return base::unexpected("an about:blank started by no document");
      }
      frame.local_navigation_policy_count = DecodeUint32(payload.substr(9, 4));
      // A traversal takes the policies that the library kept, none of its
      // initiator's.
      if (frame.local_navigation_kind == PageLocalNavigationKind::kTraversal &&
          frame.local_navigation_policy_count != 0) {
        return base::unexpected("a local traversal that takes policies");
      }
      // A blob: one and a traversal name their URL, the rest of the payload
      // but for a traversal's number, its last 8 bytes, and no other names
      // one.
      const size_t number_size =
          frame.local_navigation_kind == PageLocalNavigationKind::kTraversal
              ? 8
              : 0;
      if (payload.size() < 13 + number_size ||
          LocalNavigationNamesUrl(frame.local_navigation_kind) !=
              (payload.size() > 13 + number_size)) {
        return base::unexpected(
            WrongSize("about:blank navigation", payload.size()));
      }
      const size_t url_size = payload.size() - 13 - number_size;
      if (number_size != 0) {
        frame.local_traversal_number =
            DecodeUint64(std::string_view(payload).substr(13 + url_size));
      }
      frame.local_navigation_url = std::move(payload).substr(13, url_size);
      if (!IsText(frame.local_navigation_url)) {
        return base::unexpected("a local navigation's URL that is not UTF-8");
      }
      return frame;
    }
    case PageMessage::kDocumentOpened:
      if (payload.size() != 8) {
        return base::unexpected(WrongSize("document opened", payload.size()));
      }
      frame.opener = DecodeUint64(payload);
      if (frame.opener == kNoDocument) {
        return base::unexpected("a document opened by no document");
      }
      return frame;
    case PageMessage::kTraversalRequest: {
      if (payload.size() < 27) {
        return base::unexpected(WrongSize("traversal request", payload.size()));
      }
      const std::string_view bytes = payload;
      frame.traversal.number = DecodeUint64(bytes.substr(0, 8));
      frame.traversal.record = DecodeUint64(bytes.substr(8, 8));
      frame.traversal.stored_document = DecodeUint64(bytes.substr(16, 8));
      const uint8_t flags = static_cast<uint8_t>(bytes[24]);
      if (frame.traversal.record == kNoDocument) {
        return base::unexpected("a traversal to the record of document 0");
      }
      if (flags > 1) {
        return base::unexpected(base::StrCat(
            {"a traversal request with flags ", base::NumberToString(flags)}));
      }
      frame.traversal.same_document_entry = flags != 0;
      const uint8_t policy = static_cast<uint8_t>(bytes[25]);
      if (policy > kLastReferrerPolicy) {
        return base::unexpected(
            base::StrCat({"a traversal request with referrer policy ",
                          base::NumberToString(policy)}));
      }
      frame.traversal.referrer_policy = static_cast<PageReferrerPolicy>(policy);
      if (!IsText(bytes.substr(26))) {
        return base::unexpected("a traversal request whose URL is not UTF-8");
      }
      frame.traversal.url = std::string(bytes.substr(26));
      return frame;
    }
    case PageMessage::kRecordsReleased: {
      if (payload.empty() || payload.size() % 8 != 0) {
        return base::unexpected(WrongSize("records released", payload.size()));
      }
      const std::string_view bytes = payload;
      for (size_t i = 0; i < bytes.size(); i += 8) {
        const uint64_t record = DecodeUint64(bytes.substr(i, 8));
        if (record == kNoDocument) {
          return base::unexpected("a released record of document 0");
        }
        frame.released_records.push_back(record);
      }
      return frame;
    }
    case PageMessage::kFrameAttributes: {
      if (payload.empty()) {
        return base::unexpected(
            WrongSize("frame's attributes", payload.size()));
      }
      if ((static_cast<uint8_t>(payload[0]) &
           ~(kCredentiallessAttribute | kDownloadsSandboxedAttribute)) != 0) {
        return base::unexpected("a frame's attributes that are not valid");
      }
      frame.frame_credentialless =
          (static_cast<uint8_t>(payload[0]) & kCredentiallessAttribute) != 0;
      frame.frame_downloads_sandboxed = (static_cast<uint8_t>(payload[0]) &
                                         kDownloadsSandboxedAttribute) != 0;
      // RenderFrameHostImpl::DidChangeIframeAttributes(): the csp attribute
      // goes out as Sec-Required-CSP, so the browser takes none that is no
      // header value of ASCII (ValidateIframeAttributeHeaderValue()).
      const std::string_view csp_attribute =
          std::string_view(payload).substr(1);
      if (!base::IsStringASCII(csp_attribute) ||
          !IsValidHeaderValue(csp_attribute) ||
          csp_attribute.size() > kMaxCspAttributeSize) {
        return base::unexpected(
            "a frame's csp attribute that is not a header value of ASCII of "
            "at most 4096 bytes");
      }
      frame.frame_csp_attribute = std::string(csp_attribute);
      return frame;
    }
    case PageMessage::kDocumentStored:
    case PageMessage::kDocumentRestored:
    case PageMessage::kDocumentEvicted:
      if (payload.size() != 8) {
        return base::unexpected(
            WrongSize("document of the back/forward cache", payload.size()));
      }
      frame.cached_document = DecodeUint64(payload);
      if (frame.cached_document == kNoDocument) {
        return base::unexpected("document 0 in the back/forward cache");
      }
      return frame;
    case PageMessage::kWindowOpened: {
      if (payload.size() != 17) {
        return base::unexpected(WrongSize("window opened", payload.size()));
      }
      const std::string_view bytes = payload;
      frame.window_opened.window = DecodeUint64(bytes.substr(0, 8));
      frame.window_opened.opener = DecodeUint64(bytes.substr(8, 8));
      frame.window_opened.flags = static_cast<uint8_t>(bytes[16]);
      if (frame.window_opened.window == kNoDocument ||
          frame.window_opened.opener == kNoDocument) {
        return base::unexpected("a window opened of document 0, or by it");
      }
      if ((frame.window_opened.flags & ~(kWindowNoOpener | kWindowSandboxed)) !=
          0) {
        return base::unexpected("a window opened with unknown flags");
      }
      return frame;
    }
    case PageMessage::kWindowClosed:
      if (payload.size() != 8) {
        return base::unexpected(WrongSize("window closed", payload.size()));
      }
      frame.closed_window = DecodeUint64(payload);
      if (frame.closed_window == kOwnWindow) {
        return base::unexpected("the Page's own window closed");
      }
      return frame;
    case PageMessage::kStorageBind: {
      base::expected<PageStorageBind, std::string> bind =
          ReadStorageBind(payload);
      if (!bind.has_value()) {
        return base::unexpected(std::move(bind).error());
      }
      frame.storage_bind = *bind;
      return frame;
    }
    case PageMessage::kStorageGetAll:
      if (payload.size() != 16) {
        return base::unexpected(
            WrongSize("question for a storage area", payload.size()));
      }
      frame.storage_get_all.area =
          DecodeUint64(std::string_view(payload).substr(0, 8));
      frame.storage_get_all.observer =
          DecodeUint64(std::string_view(payload).substr(8, 8));
      return frame;
    case PageMessage::kStoragePut:
    case PageMessage::kStorageDelete:
    case PageMessage::kStorageDeleteAll: {
      base::expected<PageStorageMutation, std::string> mutation =
          ReadStorageMutation(frame.type, payload);
      if (!mutation.has_value()) {
        return base::unexpected(std::move(mutation).error());
      }
      frame.storage_mutation = *std::move(mutation);
      return frame;
    }
    case PageMessage::kStorageUnbind:
      if (payload.size() != 8) {
        return base::unexpected(WrongSize("storage area", payload.size()));
      }
      frame.storage_unbind = DecodeUint64(payload);
      return frame;
    case PageMessage::kNetworkHint: {
      if (payload.size() < 2) {
        return base::unexpected(WrongSize("network hint", payload.size()));
      }
      const std::string_view bytes = payload;
      const uint8_t hint_type = static_cast<uint8_t>(bytes[0]);
      const uint8_t allow_credentials = static_cast<uint8_t>(bytes[1]);
      if (hint_type > static_cast<uint8_t>(PageNetworkHintType::kPreconnect)) {
        return base::unexpected(base::StrCat(
            {"a network hint of type ", base::NumberToString(hint_type)}));
      }
      // Only a preconnect says whether its connection carries credentials.
      if (allow_credentials > 1 ||
          (allow_credentials &&
           hint_type !=
               static_cast<uint8_t>(PageNetworkHintType::kPreconnect))) {
        return base::unexpected(
            base::StrCat({"a network hint whose credentials byte is ",
                          base::NumberToString(allow_credentials)}));
      }
      if (!IsText(bytes.substr(2))) {
        return base::unexpected("a network hint whose URL is not UTF-8");
      }
      frame.network_hint.type = static_cast<PageNetworkHintType>(hint_type);
      frame.network_hint.allow_credentials = allow_credentials == 1;
      frame.network_hint.url = std::string(bytes.substr(2));
      return frame;
    }
    case PageMessage::kStart:
    case PageMessage::kEvaluate:
    case PageMessage::kResponseStarted:
    case PageMessage::kResponseBody:
    case PageMessage::kResponseEnded:
    case PageMessage::kCookies:
    case PageMessage::kCookieStoreCookies:
    case PageMessage::kCookieStoreStored:
    case PageMessage::kCookieStoreChange:
    case PageMessage::kBroadcastReceived:
    case PageMessage::kStorageEntries:
    case PageMessage::kStorageKeyChanged:
    case PageMessage::kStorageKeyChangeFailed:
    case PageMessage::kStorageKeyDeleted:
    case PageMessage::kStorageAllDeleted:
    case PageMessage::kStoragePart:
    case PageMessage::kCacheStorageAnswer:
    case PageMessage::kIndexedDbCallback:
    case PageMessage::kStorageBucketsAnswer:
    case PageMessage::kRequestBodyCredit:
    case PageMessage::kUploadProgress:
    case PageMessage::kLocalNetworkPermissions:
    case PageMessage::kCorsError:
    case PageMessage::kPermissionsPolicy:
    case PageMessage::kIsolation:
    case PageMessage::kAgentClusterRequest:
    case PageMessage::kRestore:
    case PageMessage::kEvictDocument:
    case PageMessage::kRedirect:
    case PageMessage::kViolation:
    case PageMessage::kMixedContentFound:
    case PageMessage::kFontTables:
    case PageMessage::kInput:
    case PageMessage::kLocate:
      return base::unexpected(WrongWay(type, "a Page"));
  }
  NOTREACHED();
}

base::expected<FrameFromSession, std::string> ReadFrameFromSession(
    uint32_t type,
    std::string payload) {
  if (!IsKnown(type)) {
    return base::unexpected(UnknownType(type));
  }
  FrameFromSession frame;
  frame.type = static_cast<PageMessage>(type);
  switch (frame.type) {
    case PageMessage::kHello: {
      base::expected<uint32_t, std::string> version = ReadHello(payload);
      if (!version.has_value()) {
        return base::unexpected(std::move(version).error());
      }
      frame.version = *version;
      return frame;
    }
    case PageMessage::kRefused: {
      base::expected<std::string, std::string> reason =
          ReadRefused(std::move(payload));
      if (!reason.has_value()) {
        return base::unexpected(std::move(reason).error());
      }
      frame.reason = *std::move(reason);
      return frame;
    }
    case PageMessage::kStart: {
      base::expected<PageStart, std::string> start = ReadStartPayload(payload);
      if (!start.has_value()) {
        return base::unexpected(std::move(start).error());
      }
      frame.start = *std::move(start);
      return frame;
    }
    case PageMessage::kEvaluate: {
      if (payload.size() < 16) {
        return base::unexpected(WrongSize("script", payload.size()));
      }
      const std::string_view bytes = payload;
      if (!IsText(bytes.substr(16))) {
        return base::unexpected("a script that is not UTF-8");
      }
      frame.call = DecodeUint64(bytes.substr(0, 8));
      frame.window = DecodeUint64(bytes.substr(8, 8));
      frame.script = payload.substr(16);
      return frame;
    }
    case PageMessage::kResponseStarted: {
      base::expected<PageResponseStarted, std::string> response =
          ReadResponseStarted(payload);
      if (!response.has_value()) {
        return base::unexpected(std::move(response).error());
      }
      frame.response = *std::move(response);
      return frame;
    }
    case PageMessage::kResponseBody: {
      base::expected<PageResponseBody, std::string> body =
          ReadResponseBody(std::move(payload));
      if (!body.has_value()) {
        return base::unexpected(std::move(body).error());
      }
      frame.body = *std::move(body);
      return frame;
    }
    case PageMessage::kResponseEnded: {
      base::expected<PageResponseEnded, std::string> ended =
          ReadResponseEnded(payload);
      if (!ended.has_value()) {
        return base::unexpected(std::move(ended).error());
      }
      frame.ended = *std::move(ended);
      return frame;
    }
    case PageMessage::kCookies:
      if (payload.size() < 8) {
        return base::unexpected(WrongSize("cookies", payload.size()));
      }
      frame.cookies_answer = DecodeUint64(std::string_view(payload));
      frame.cookies = payload.substr(8);
      return frame;
    case PageMessage::kCookieStoreCookies: {
      base::expected<PageCookieStoreCookies, std::string> cookies =
          ReadCookieStoreCookies(payload);
      if (!cookies.has_value()) {
        return base::unexpected(std::move(cookies).error());
      }
      frame.cookie_store_cookies = *std::move(cookies);
      return frame;
    }
    case PageMessage::kCookieStoreStored:
      if (payload.size() != 9 || static_cast<uint8_t>(payload[8]) > 1) {
        return base::unexpected(
            WrongSize("CookieStore answer", payload.size()));
      }
      frame.cookie_store_stored_answer =
          DecodeUint64(std::string_view(payload).substr(0, 8));
      frame.cookie_store_stored = payload[8] == 1;
      return frame;
    case PageMessage::kCookieStoreChange: {
      base::expected<PageCookieStoreChange, std::string> change =
          ReadCookieStoreChange(payload);
      if (!change.has_value()) {
        return base::unexpected(std::move(change).error());
      }
      frame.cookie_store_change = *std::move(change);
      return frame;
    }
    case PageMessage::kBroadcastReceived: {
      std::string_view bytes = payload;
      std::string_view storage_key;
      if (!TakeSized(bytes, storage_key) || !IsText(storage_key)) {
        return base::unexpected("a received broadcast that is not valid");
      }
      base::expected<PageBroadcast, std::string> broadcast =
          ReadBroadcast(bytes);
      if (!broadcast.has_value()) {
        return base::unexpected(std::move(broadcast).error());
      }
      frame.broadcast = *std::move(broadcast);
      frame.broadcast.storage_key = std::string(storage_key);
      return frame;
    }
    case PageMessage::kCacheStorageAnswer: {
      base::expected<PageCacheStorageAnswer, std::string> answer =
          ReadCacheStorageAnswer(payload);
      if (!answer.has_value()) {
        return base::unexpected(std::move(answer).error());
      }
      frame.cache_storage_answer = *std::move(answer);
      return frame;
    }
    case PageMessage::kIndexedDbCallback: {
      base::expected<PageIndexedDbCallback, std::string> callback =
          ReadIndexedDbCallback(payload);
      if (!callback.has_value()) {
        return base::unexpected(std::move(callback).error());
      }
      frame.indexed_db_callback = *std::move(callback);
      return frame;
    }
    case PageMessage::kStorageBucketsAnswer: {
      base::expected<PageStorageBucketAnswer, std::string> answer =
          ReadStorageBucketAnswer(payload);
      if (!answer.has_value()) {
        return base::unexpected(std::move(answer).error());
      }
      frame.storage_bucket_answer = *std::move(answer);
      return frame;
    }
    case PageMessage::kFontTables: {
      base::expected<PageFontTables, std::string> tables =
          ReadFontAnswer(payload);
      if (!tables.has_value()) {
        return base::unexpected(std::move(tables).error());
      }
      frame.font_tables = *std::move(tables);
      return frame;
    }
    case PageMessage::kInput: {
      base::expected<PageInput, std::string> input =
          ReadInputPayload(std::move(payload));
      if (!input.has_value()) {
        return base::unexpected(std::move(input).error());
      }
      frame.input = *std::move(input);
      return frame;
    }
    case PageMessage::kLocate: {
      base::expected<PageLocate, std::string> locate =
          ReadLocatePayload(payload);
      if (!locate.has_value()) {
        return base::unexpected(std::move(locate).error());
      }
      frame.locate = *std::move(locate);
      return frame;
    }
    case PageMessage::kRequestBodyCredit: {
      base::expected<PageCredit, std::string> credit = ReadCredit(payload);
      if (!credit.has_value()) {
        return base::unexpected(std::move(credit).error());
      }
      frame.request_body_credit = *credit;
      return frame;
    }
    case PageMessage::kUploadProgress: {
      base::expected<PageUploadProgress, std::string> progress =
          ReadUploadProgress(payload);
      if (!progress.has_value()) {
        return base::unexpected(std::move(progress).error());
      }
      frame.upload_progress = *progress;
      return frame;
    }
    case PageMessage::kCorsError: {
      base::expected<PageCorsError, std::string> error = ReadCorsError(payload);
      if (!error.has_value()) {
        return base::unexpected(std::move(error).error());
      }
      frame.cors_error = *error;
      return frame;
    }
    case PageMessage::kLocalNetworkPermissions: {
      base::expected<PageLocalNetworkPermissions, std::string> permissions =
          ReadLocalNetworkPermissions(payload);
      if (!permissions.has_value()) {
        return base::unexpected(std::move(permissions).error());
      }
      frame.local_network_permissions = *permissions;
      return frame;
    }
    case PageMessage::kPermissionsPolicy: {
      base::expected<PagePermissionsPolicy, std::string> policy =
          ReadPermissionsPolicy(payload);
      if (!policy.has_value()) {
        return base::unexpected(std::move(policy).error());
      }
      frame.permissions_policy = *std::move(policy);
      return frame;
    }
    case PageMessage::kIsolation: {
      base::expected<PageIsolation, std::string> isolation =
          ReadIsolation(payload);
      if (!isolation.has_value()) {
        return base::unexpected(std::move(isolation).error());
      }
      frame.isolation = *isolation;
      return frame;
    }
    case PageMessage::kAgentClusterRequest: {
      base::expected<PageAgentClusterRequest, std::string> request =
          ReadAgentClusterRequest(payload);
      if (!request.has_value()) {
        return base::unexpected(std::move(request).error());
      }
      frame.agent_cluster_request = *std::move(request);
      return frame;
    }
    case PageMessage::kRestore:
      if (payload.size() != 8) {
        return base::unexpected(WrongSize("restore", payload.size()));
      }
      frame.restore = DecodeUint64(payload);
      return frame;
    case PageMessage::kEvictDocument:
      if (payload.size() != 8) {
        return base::unexpected(WrongSize("eviction", payload.size()));
      }
      frame.evicted_document = DecodeUint64(payload);
      if (frame.evicted_document == kNoDocument) {
        return base::unexpected("an eviction of document 0");
      }
      return frame;
    case PageMessage::kRedirect:
      if (payload.size() <= 9 || !IsText(payload.substr(9))) {
        return base::unexpected("a redirect that names no URL in UTF-8");
      }
      if (payload[8] != 0 && payload[8] != 1) {
        return base::unexpected(
            "a redirect whose upgrade byte is neither 0 nor 1");
      }
      frame.redirect.number = DecodeUint64(payload);
      frame.redirect.insecure_scheme_was_upgraded = payload[8] == 1;
      frame.redirect.new_url = payload.substr(9);
      return frame;
    case PageMessage::kViolation: {
      base::expected<PageViolation, std::string> violation =
          ReadViolation(payload);
      if (!violation.has_value()) {
        return base::unexpected(std::move(violation).error());
      }
      frame.violation = *std::move(violation);
      return frame;
    }
    case PageMessage::kMixedContentFound: {
      base::expected<PageMixedContent, std::string> found =
          ReadMixedContentFound(payload);
      if (!found.has_value()) {
        return base::unexpected(std::move(found).error());
      }
      frame.mixed_content = *std::move(found);
      return frame;
    }
    case PageMessage::kStorageEntries: {
      base::expected<PageStorageEntries, std::string> entries =
          ReadStorageEntries(payload);
      if (!entries.has_value()) {
        return base::unexpected(std::move(entries).error());
      }
      frame.storage_entries = *std::move(entries);
      return frame;
    }
    case PageMessage::kStorageKeyChanged:
    case PageMessage::kStorageKeyChangeFailed:
    case PageMessage::kStorageKeyDeleted:
    case PageMessage::kStorageAllDeleted: {
      base::expected<PageStorageEvent, std::string> event =
          ReadStorageEvent(frame.type, payload);
      if (!event.has_value()) {
        return base::unexpected(std::move(event).error());
      }
      frame.storage_event = *std::move(event);
      return frame;
    }
    case PageMessage::kStoragePart:
      // The Page joins the parts with the event that follows them before it
      // reads that, and reads a part alone only for its type.
      frame.storage_part = std::move(payload);
      return frame;
    case PageMessage::kEvaluated:
    case PageMessage::kConsole:
    case PageMessage::kUncaughtError:
    case PageMessage::kRequest:
    case PageMessage::kCredit:
    case PageMessage::kGetCookies:
    case PageMessage::kSetCookie:
    case PageMessage::kLoaded:
    case PageMessage::kCancel:
    case PageMessage::kSendDeferredRequest:
    case PageMessage::kRequestPriority:
    case PageMessage::kFollowRedirect:
    case PageMessage::kKnownGap:
    case PageMessage::kCookieStoreGet:
    case PageMessage::kCookieStoreSet:
    case PageMessage::kCookieStoreListen:
    case PageMessage::kBroadcast:
    case PageMessage::kCacheStorage:
    case PageMessage::kIndexedDb:
    case PageMessage::kStorageBuckets:
    case PageMessage::kDocumentCommitted:
    case PageMessage::kSameDocumentNavigation:
    case PageMessage::kAboutBlankNavigation:
    case PageMessage::kDocumentOpened:
    case PageMessage::kWorkerStarted:
    case PageMessage::kContextGone:
    case PageMessage::kStorageBind:
    case PageMessage::kStorageGetAll:
    case PageMessage::kStoragePut:
    case PageMessage::kStorageDelete:
    case PageMessage::kStorageDeleteAll:
    case PageMessage::kStorageUnbind:
    case PageMessage::kNetworkHint:
    case PageMessage::kRequestBodyPart:
    case PageMessage::kRequestBodyEnded:
    case PageMessage::kUploadProgressTaken:
    case PageMessage::kTraversalRequest:
    case PageMessage::kRecordsReleased:
    case PageMessage::kDocumentStored:
    case PageMessage::kDocumentRestored:
    case PageMessage::kDocumentEvicted:
    case PageMessage::kFrameAttributes:
    case PageMessage::kPolicyAdded:
    case PageMessage::kWindowOpened:
    case PageMessage::kWindowClosed:
    case PageMessage::kGetFontTables:
    case PageMessage::kInputPlayed:
    case PageMessage::kLocated:
    case PageMessage::kGetLocalNetworkPermissions:
      return base::unexpected(WrongWay(type, "a Session"));
  }
  NOTREACHED();
}

FrameReader::FrameReader() = default;
FrameReader::~FrameReader() = default;

void FrameReader::Append(base::span<const uint8_t> bytes) {
  // What was taken already goes, so that the buffer holds one frame at most and
  // what has arrived of the next.
  if (offset_ > 0) {
    buffer_.erase(0, offset_);
    offset_ = 0;
  }
  buffer_.append(base::as_string_view(bytes));
}

FrameReader::Result FrameReader::Next(uint32_t& type,
                                      std::string& payload,
                                      size_t& size) {
  const std::string_view rest = std::string_view(buffer_).substr(offset_);
  if (rest.size() < kFrameHeaderSize) {
    return Result::kNeedMore;
  }
  size = DecodeUint32(rest.substr(0, 4));
  if (size > kMaxPayloadSize) {
    return Result::kTooLarge;
  }
  if (rest.size() - kFrameHeaderSize < size) {
    return Result::kNeedMore;
  }
  type = DecodeUint32(rest.substr(4, 4));
  payload.assign(rest.substr(kFrameHeaderSize, size));
  offset_ += kFrameHeaderSize + size;
  return Result::kFrame;
}

}  // namespace mitto
