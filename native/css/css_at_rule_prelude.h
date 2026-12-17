// Copyright 2014 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The preludes of the at-rules whose blocks mitto does not parse yet, as far as
// whether one parses. A rule whose prelude does not is dropped, and then the
// @import rules after it still count.
//
// Known Gap: style() of @container with more in it than one query, which Blink
// refuses, passes.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_impl.cc
// Upstream: third_party/blink/renderer/core/css/parser/conditional_parser.cc
// Upstream: third_party/blink/renderer/core/css/parser/container_query_parser.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc
// Upstream: third_party/blink/renderer/core/css/style_scope.cc

#ifndef MITTO_CSS_CSS_AT_RULE_PRELUDE_H_
#define MITTO_CSS_CSS_AT_RULE_PRELUDE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_at_rule_id.h"
#include "mitto/css/css_nesting_type.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_selector.h"
#include "mitto/css/css_selector_parser.h"
#include "mitto/css/css_token_stream.h"

namespace mitto {

// Consumes the prelude of the at-rule `id`, one of @container, @counter-style,
// @font-feature-values, @font-palette-values, @function, @position-try, @scope
// and @view-transition, and returns whether it has what it must have. Then what
// is left up to the rule's block is an error too. `selector_context`,
// `nesting_type` and `parent` are for the selectors of @scope, as
// ConsumeCssSelectorList() takes them.
bool ConsumeUnparsedAtRulePrelude(
    CssAtRuleId id,
    CssTokenStream& stream,
    const CssParserContext& context,
    const CssSelectorParserContext& selector_context,
    CssNestingType nesting_type,
    const scoped_refptr<const CssSelectorList>& parent);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_AT_RULE_PRELUDE_H_
