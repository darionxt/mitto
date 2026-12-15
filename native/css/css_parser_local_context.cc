// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_local_context.cc

#include "mitto/css/css_parser_local_context.h"

#include <utility>

namespace mitto {

CssParserLocalContext::CssParserLocalContext() = default;

CssParserLocalContext::CssParserLocalContext(CssPropertyName property_name,
                                             CssPropertyId current_shorthand)
    : current_shorthand_(current_shorthand),
      unresolved_property_name_(std::move(property_name)) {}

CssParserLocalContext::~CssParserLocalContext() = default;

// static
CssParserLocalContext CssParserLocalContext::WithoutProperty() {
  return CssParserLocalContext();
}

}  // namespace mitto
