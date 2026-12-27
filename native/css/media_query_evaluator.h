// CSS Media Query Evaluator
//
// Copyright (C) 2006 Kimmo Kinnunen <kimmo.t.kinnunen@nokia.com>.
// Copyright (C) 2013 Apple Inc. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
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
// Media Queries' evaluation, as Blink's MediaQueryEvaluator works out each
// media feature from MediaValues:
// https://drafts.csswg.org/mediaqueries-5/#media-descriptor-table
//
// Upstream: third_party/blink/renderer/core/css/media_query_evaluator.cc

#ifndef MITTO_CSS_MEDIA_QUERY_EVALUATOR_H_
#define MITTO_CSS_MEDIA_QUERY_EVALUATOR_H_

#include <optional>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "mitto/css/css_value.h"
#include "mitto/css/media_query.h"
#include "mitto/css/media_values.h"

namespace mitto {

class CssLengthResolver;

// The size of a container in CSS pixels, along each axis that it has one for.
struct ContainerSizeValues {
  std::optional<double> width;
  std::optional<double> height;
  // Whether its lines are horizontal, so that its inline size is its width.
  bool is_horizontal = true;
  // Whether a length needs a unit, as in any document but one in quirks mode.
  bool strict_mode = true;
};

// What the features that an evaluator was asked go by.
struct MediaQueryResultFlags {
  bool GoesByViewport() const {
    return is_viewport_dependent || has_viewport_units;
  }

  bool is_viewport_dependent = false;
  // Whether a value to compare with has a unit such as vw. As in Blink, that
  // alone doesn't make a style sheet follow the viewport.
  bool has_viewport_units = false;
};

class MediaQueryEvaluator {
 public:
  // Adds to `result_flags`, if it is given one.
  explicit MediaQueryEvaluator(const MediaValues& media_values,
                               MediaQueryResultFlags* result_flags = nullptr);
  MediaQueryEvaluator(const MediaQueryEvaluator&) = delete;
  MediaQueryEvaluator& operator=(const MediaQueryEvaluator&) = delete;
  ~MediaQueryEvaluator();

  // Whether any query of the list matches, and true for an empty list.
  bool Eval(const MediaQuerySet& query_set) const;
  KleeneValue Eval(const MediaQuery& query) const;
  KleeneValue Eval(const ConditionalExpNode& node) const;
  KleeneValue EvalFeature(const MediaQueryExp& exp) const;

  // What a container of the size answers to a feature of a size in @container,
  // whose lengths `resolver` turns into CSS pixels.
  static KleeneValue EvalContainerSize(const MediaQueryExp& exp,
                                       const ContainerSizeValues& size,
                                       const CssLengthResolver& resolver);

  // Whether `reference` compares with `query` as a <style-range> has it. Both
  // are computed values. `query` comes before `op` if `is_reversed`, as 1px in
  // style(1px < --a).
  static KleeneValue EvalStyleRange(const CssValue& reference,
                                    const CssValue& query,
                                    MediaQueryOperator op,
                                    bool is_reversed);

 private:
  bool MediaTypeMatch(const std::u16string& media_type) const;

  const raw_ref<const MediaValues> media_values_;
  const raw_ptr<MediaQueryResultFlags> result_flags_;
};

}  // namespace mitto

#endif  // MITTO_CSS_MEDIA_QUERY_EVALUATOR_H_
