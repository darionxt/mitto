// Copyright 2014 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Whether Chrome plays what a page asks decodingInfo() for with ClearKey,
// org.w3.clearkey, the one key system that every browser has: it decrypts with
// keys that the page gives it, and has neither an identifier nor anything to
// keep. Nothing is decrypted here.
//
// Upstream: third_party/blink/renderer/platform/media/key_system_config_selector.cc
// Upstream: media/base/key_systems_impl.cc
// Upstream: media/base/eme_constants.h
// Upstream: media/base/eme_constants.cc

#ifndef MITTO_MEDIA_CLEAR_KEY_H_
#define MITTO_MEDIA_CLEAR_KEY_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/media/decoding_info.h"
#include "mitto/media/platform_decoders.h"

namespace mitto::media {

inline constexpr std::u16string_view kClearKeyKeySystem = u"org.w3.clearkey";

// What a page asks of a key system for one stream: a
// MediaKeySystemMediaCapability.
struct KeySystemCapability {
  // As the page wrote it, and read.
  std::u16string content_type;
  StreamType type;
  std::u16string robustness;
  std::optional<std::u16string> encryption_scheme;
};

// A MediaKeySystemConfiguration, as decodingInfo() makes it.
struct KeySystemConfiguration {
  KeySystemConfiguration();
  KeySystemConfiguration(const KeySystemConfiguration&);
  KeySystemConfiguration(KeySystemConfiguration&&);
  KeySystemConfiguration& operator=(const KeySystemConfiguration&);
  KeySystemConfiguration& operator=(KeySystemConfiguration&&);
  ~KeySystemConfiguration();

  // Empty if the page named none.
  std::u16string init_data_type;
  // "required", "optional" or "not-allowed".
  std::u16string distinctive_identifier = u"optional";
  std::u16string persistent_state = u"optional";
  std::vector<std::u16string> session_types;
  std::optional<KeySystemCapability> audio;
  std::optional<KeySystemCapability> video;
};

// The configuration that ClearKey gives a page that asks for `candidate`, with
// nothing left "optional", or nothing if it does not support it.
std::optional<KeySystemConfiguration> SelectClearKeyConfiguration(
    const KeySystemConfiguration& candidate,
    const PlatformDecoders& decoders);

}  // namespace mitto::media

#endif  // MITTO_MEDIA_CLEAR_KEY_H_
