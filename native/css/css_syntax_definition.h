// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What values a registered custom property, a function's parameter or an
// attr() takes: https://drafts.csswg.org/css-values-5/#css-syntax
//
// Known Gap: <image>, <transform-function> and <transform-list> take any value.
//
// Upstream: third_party/blink/renderer/core/css/css_syntax_definition.h
// Upstream: third_party/blink/renderer/core/css/css_syntax_definition.cc
// Upstream: third_party/blink/renderer/core/css/css_syntax_component.h
// Upstream: third_party/blink/renderer/core/css/css_syntax_component.cc
// Upstream: third_party/blink/renderer/core/css/css_syntax_string_parser.h
// Upstream: third_party/blink/renderer/core/css/css_syntax_string_parser.cc

#ifndef MITTO_CSS_CSS_SYNTAX_DEFINITION_H_
#define MITTO_CSS_CSS_SYNTAX_DEFINITION_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value.h"

namespace mitto {

enum class CssSyntaxType {
  // Any value at all, which "*" stands for.
  kTokenStream,
  // The ident that the component holds.
  kIdent,
  kLength,
  kNumber,
  kPercentage,
  kLengthPercentage,
  kColor,
  kImage,
  kUrl,
  kInteger,
  kAngle,
  kTime,
  kResolution,
  kTransformFunction,
  kTransformList,
  kCustomIdent,
  kString,
};

enum class CssSyntaxRepeat { kNone, kSpaceSeparated, kCommaSeparated };

struct CssSyntaxComponent {
  bool operator==(const CssSyntaxComponent&) const = default;

  std::u16string ToString() const;

  CssSyntaxType type = CssSyntaxType::kTokenStream;
  // Empty but for kIdent.
  std::u16string ident;
  CssSyntaxRepeat repeat = CssSyntaxRepeat::kNone;
};

class CssSyntaxDefinition {
 public:
  // The <syntax> at the next token, or nullopt with nothing consumed.
  static std::optional<CssSyntaxDefinition> Consume(
      CssTokenStream& stream,
      const bindings::RuntimeFeatureSet& features);
  // The same for one <syntax-component>, which is never "*".
  static std::optional<CssSyntaxDefinition> ConsumeComponent(
      CssTokenStream& stream,
      const bindings::RuntimeFeatureSet& features);
  // The syntax that `string` is, as the syntax descriptor of @property and
  // CSS.registerProperty() write one, or nullopt. It differs from Consume() of
  // the same text in what no page writes, such as comments.
  static std::optional<CssSyntaxDefinition> FromString(
      std::u16string_view string,
      const bindings::RuntimeFeatureSet& features);
  static CssSyntaxDefinition CreateUniversal();
  // <number> | <length> | <percentage> | <angle> | <time> | <resolution>
  static CssSyntaxDefinition CreateNumeric();

  // `components` is not empty.
  explicit CssSyntaxDefinition(std::vector<CssSyntaxComponent> components);
  CssSyntaxDefinition(const CssSyntaxDefinition&);
  CssSyntaxDefinition& operator=(const CssSyntaxDefinition&);
  CssSyntaxDefinition(CssSyntaxDefinition&&);
  CssSyntaxDefinition& operator=(CssSyntaxDefinition&&);
  ~CssSyntaxDefinition();

  bool operator==(const CssSyntaxDefinition&) const = default;

  bool IsUniversal() const;
  bool ContainsUrlComponent() const;
  const std::vector<CssSyntaxComponent>& Components() const {
    return components_;
  }

  // The value that all of `text` is by the first component that it fits, or
  // null. As the Runtime does not parse images and transforms yet, any value
  // without a CSS-wide keyword fits those, as it does "*".
  scoped_refptr<const CssValue> Parse(
      std::u16string_view text,
      const CssParserContext& context,
      CssParserLocalContext& local_context) const;

  std::u16string ToString() const;

 private:
  std::vector<CssSyntaxComponent> components_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_SYNTAX_DEFINITION_H_
