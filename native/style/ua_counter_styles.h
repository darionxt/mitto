// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/ua_counter_style_map.cc

// The counter styles that Chrome has without any sheet, as the text of their
// @counter-style rules.

#ifndef MITTO_STYLE_UA_COUNTER_STYLES_H_
#define MITTO_STYLE_UA_COUNTER_STYLES_H_

#include <optional>
#include <string_view>

namespace mitto {

// The descriptors of the style of that name, or nullopt if there is none. The
// parser takes them in the mode of the user agent's sheets only.
std::optional<std::string_view> DescriptorsOfUaCounterStyle(
    std::string_view name);

}  // namespace mitto

#endif  // MITTO_STYLE_UA_COUNTER_STYLES_H_
