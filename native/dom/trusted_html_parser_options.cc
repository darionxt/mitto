// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/trusted_html_parser_options.h"

#include <utility>

#include "mitto/bindings/v8_trusted_html_parser_options.h"

namespace mitto {

TrustedHTMLParserOptions::TrustedHTMLParserOptions(
    std::optional<SanitizerConfiguration> sanitizer,
    bool run_scripts)
    : sanitizer_(std::move(sanitizer)), run_scripts_(run_scripts) {}

TrustedHTMLParserOptions::~TrustedHTMLParserOptions() = default;

const bindings::WrapperTypeInfo* TrustedHTMLParserOptions::GetWrapperTypeInfo()
    const {
  return &bindings::V8TrustedHTMLParserOptions::kWrapperTypeInfo;
}

}  // namespace mitto
