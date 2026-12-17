// Copyright 2014 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS Media Query
//
// Copyright (C) 2006 Kimmo Kinnunen <kimmo.t.kinnunen@nokia.com>.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
// Copyright (C) 2013 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Media Queries' parser, as Blink's MediaQueryParser parses a media query
// list for matchMedia() and a media attribute:
// https://drafts.csswg.org/mediaqueries-5/#mq-syntax
//
// A query that does not parse becomes "not all", and a condition of a
// syntax that Blink does not know becomes <general-enclosed>, which is
// unknown when evaluated and written back as it was given. Which media
// features parse follows the runtime-enabled features the parser is given.
//
// Upstream: third_party/blink/renderer/core/css/parser/media_query_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/media_query_parser.cc
// Upstream: third_party/blink/renderer/core/css/parser/conditional_parser.cc
// Upstream: third_party/blink/renderer/core/css/media_query_exp.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#ifndef MITTO_CSS_MEDIA_QUERY_PARSER_H_
#define MITTO_CSS_MEDIA_QUERY_PARSER_H_

#include <memory>
#include <string_view>

#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/media_query.h"

namespace mitto {

class CssTokenStream;

// The runtime-enabled features that decide which media features parse, as
// Chrome's stable set on Windows has them unless a Page's set says else.
struct MediaQueryFeatures {
  bool forced_colors = true;
  bool inverted_colors = false;
  bool prefers_reduced_data = false;
  bool video_dynamic_range = false;
  bool navigation_controls = false;
  bool viewport_segments = true;
  bool device_posture = true;
  bool additional_windowing_controls = false;
  bool scrolled_container_queries = true;
  bool style_range_queries = true;
  // All of them, for the values.
  bindings::RuntimeFeatureSet runtime_features =
      bindings::RuntimeFeatureSet::Stable();

  static MediaQueryFeatures From(const bindings::RuntimeFeatureSet& features);
};

// The features that parentheses or a function of a condition may test, such as
// the media features or those of scroll-state(). As Blink's
// MediaQueryParser::FeatureSet. A name is in lower case unless
// IsCaseSensitive().
class MediaFeatureSet {
 public:
  virtual bool IsAllowed(std::u16string_view feature) const = 0;
  virtual bool IsAllowedWithoutValue(std::u16string_view feature) const = 0;
  virtual bool IsCaseSensitive(std::u16string_view feature) const = 0;
  // Whether the feature may be in a range, such as 1px < width.
  virtual bool IsRangeTypeFeature(std::u16string_view feature) const = 0;
  // Whether a range is one of style(), such as --a < 1px * 2, instead.
  virtual bool SupportsStyleRange() const = 0;
  // Whether the features are an element's, so that a value may count its
  // siblings.
  virtual bool SupportsElementDependent() const = 0;

 protected:
  ~MediaFeatureSet() = default;
};

// Consumes a <media-feature> of `feature_set` without its parentheses, up to
// the end of the stream or of the block that it is in. Returns null for what is
// none, and then leaves the stream anywhere in the block.
// https://drafts.csswg.org/mediaqueries-4/#typedef-media-feature
std::unique_ptr<ConditionalExpNode> ConsumeMediaFeature(
    CssTokenStream& stream,
    const MediaFeatureSet& feature_set,
    const MediaQueryFeatures& features);

// Consumes what media() in if() holds, a <media-condition> or a
// <media-feature>, or returns null and leaves the stream anywhere in the block.
std::unique_ptr<ConditionalExpNode> ConsumeMediaConditionOrFeature(
    CssTokenStream& stream,
    const MediaQueryFeatures& features);

// Parses a media query list. An empty or blank one gives an empty list,
// which matches.
std::unique_ptr<MediaQuerySet> ParseMediaQuerySet(
    std::u16string_view input,
    const MediaQueryFeatures& features);

// MediaQueryParser::ParseMediaCondition(), for a sizes attribute: one
// <media-condition> from where `stream` is, as a set of one query of type
// all, "not all" if none parses, or an empty set at the end of the stream.
std::unique_ptr<MediaQuerySet> ParseMediaCondition(
    CssTokenStream& stream,
    const MediaQueryFeatures& features);

}  // namespace mitto

#endif  // MITTO_CSS_MEDIA_QUERY_PARSER_H_
