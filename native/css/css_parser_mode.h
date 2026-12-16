// Copyright (C) 2012 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
// OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
// TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
// SUCH DAMAGE.
//
// How a style sheet or a list of declarations is parsed, with Blink's modes.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_mode.h

#ifndef MITTO_CSS_CSS_PARSER_MODE_H_
#define MITTO_CSS_CSS_PARSER_MODE_H_

#include <stdint.h>

namespace mitto {

// A property set keeps the mode it was parsed in, so that the CSSOM changes it
// by the rules of where it stands.
enum class CssParserMode : uint8_t {
  kHtmlStandardMode,
  kHtmlQuirksMode,
  // An SVG presentation attribute, where a number can stand for a length.
  kSvgAttributeMode,
  kCssFontFaceRuleMode,
  kCssKeyframeRuleMode,
  kCssPropertyRuleMode,
  kCssFontPaletteValuesRuleMode,
  kCssPositionTryRuleMode,
  kCssFunctionDescriptorsMode,
  kCssCounterStyleRuleMode,
  // The user agent style sheets, which can also use internal properties and
  // keywords.
  kUaSheetMode,
};

constexpr bool IsQuirksModeBehavior(CssParserMode mode) {
  return mode == CssParserMode::kHtmlQuirksMode;
}

constexpr bool IsUaSheetBehavior(CssParserMode mode) {
  return mode == CssParserMode::kUaSheetMode;
}

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_MODE_H_
