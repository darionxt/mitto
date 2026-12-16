// Copyright 2016 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_syntax_definition.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

#include "base/check.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_token.h"

namespace mitto {

using css_parsing_utils::AtDelimiter;
using css_parsing_utils::ConsumeIfDelimiter;

namespace {

struct TypeName {
  std::string_view name;
  CssSyntaxType type;
};

// The types that a name in "<" and ">" stands for.
constexpr auto kTypeNames = std::to_array<TypeName>({
    {"angle", CssSyntaxType::kAngle},
    {"color", CssSyntaxType::kColor},
    {"custom-ident", CssSyntaxType::kCustomIdent},
    {"image", CssSyntaxType::kImage},
    {"integer", CssSyntaxType::kInteger},
    {"length", CssSyntaxType::kLength},
    {"length-percentage", CssSyntaxType::kLengthPercentage},
    {"number", CssSyntaxType::kNumber},
    {"percentage", CssSyntaxType::kPercentage},
    {"resolution", CssSyntaxType::kResolution},
    {"string", CssSyntaxType::kString},
    {"time", CssSyntaxType::kTime},
    {"transform-function", CssSyntaxType::kTransformFunction},
    {"transform-list", CssSyntaxType::kTransformList},
    {"url", CssSyntaxType::kUrl},
});

CssSyntaxRepeat ConsumeSyntaxMultiplier(CssTokenStream& stream) {
  if (ConsumeIfDelimiter(stream, '#')) {
    return CssSyntaxRepeat::kCommaSeparated;
  }
  if (ConsumeIfDelimiter(stream, '+')) {
    return CssSyntaxRepeat::kSpaceSeparated;
  }
  return CssSyntaxRepeat::kNone;
}

// The names match in their own case alone, as in Blink.
std::optional<CssSyntaxType> ConsumeTypeName(CssTokenStream& stream) {
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kIdent) {
    return std::nullopt;
  }
  const auto found =
      std::ranges::find_if(kTypeNames, [&](const TypeName& type_name) {
        return std::ranges::equal(token.value, type_name.name);
      });
  if (found == kTypeNames.end()) {
    return std::nullopt;
  }
  stream.Consume();
  return found->type;
}

// A component without its multiplier. It may leave the stream anywhere where
// it returns nullopt.
std::optional<CssSyntaxComponent> ConsumeSyntaxSingleComponent(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  if (AtDelimiter(stream.Peek(), '<')) {
    stream.Consume();
    const std::optional<CssSyntaxType> type = ConsumeTypeName(stream);
    if (!type || !AtDelimiter(stream.Peek(), '>')) {
      return std::nullopt;
    }
    stream.Consume();
    return CssSyntaxComponent{.type = *type};
  }
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kIdent ||
      css_parsing_utils::IsCssWideKeyword(token.value, features) ||
      css_parsing_utils::IsDefaultKeyword(token.value)) {
    return std::nullopt;
  }
  return CssSyntaxComponent{
      .type = CssSyntaxType::kIdent,
      .ident = std::u16string(stream.Consume().value),
  };
}

std::optional<CssSyntaxComponent> ConsumeSyntaxComponent(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  std::optional<CssSyntaxComponent> component =
      ConsumeSyntaxSingleComponent(stream, features);
  if (!component) {
    return std::nullopt;
  }
  component->repeat = ConsumeSyntaxMultiplier(stream);
  stream.ConsumeWhitespace();
  // A <transform-list> takes no multiplier.
  if (component->type == CssSyntaxType::kTransformList &&
      component->repeat != CssSyntaxRepeat::kNone) {
    return std::nullopt;
  }
  return component;
}

}  // namespace

std::u16string CssSyntaxComponent::ToString() const {
  std::u16string text;
  if (type == CssSyntaxType::kIdent) {
    SerializeIdentifier(ident, text);
  } else if (type == CssSyntaxType::kTokenStream) {
    text = u"*";
  } else {
    const auto found = std::ranges::find(kTypeNames, type, &TypeName::type);
    CHECK(found != kTypeNames.end());
    text = u"<" + base::ASCIIToUTF16(found->name) + u">";
  }
  switch (repeat) {
    case CssSyntaxRepeat::kNone:
      return text;
    case CssSyntaxRepeat::kSpaceSeparated:
      return text + u"+";
    case CssSyntaxRepeat::kCommaSeparated:
      return text + u"#";
  }
}

// static
std::optional<CssSyntaxDefinition> CssSyntaxDefinition::Consume(
    CssTokenStream& stream,
    const bindings::RuntimeFeatureSet& features) {
  if (ConsumeIfDelimiter(stream, '*')) {
    return CreateUniversal();
  }
  stream.EnsureLookAhead();
  const CssTokenStream::State savepoint = stream.Save();
  std::vector<CssSyntaxComponent> components;
  do {
    std::optional<CssSyntaxComponent> component =
        ConsumeSyntaxComponent(stream, features);
    if (!component) {
      stream.Restore(savepoint);
      return std::nullopt;
    }
    components.push_back(*std::move(component));
  } while (ConsumeIfDelimiter(stream, '|'));
  return CssSyntaxDefinition(std::move(components));
}

// static
CssSyntaxDefinition CssSyntaxDefinition::CreateUniversal() {
  return CssSyntaxDefinition({CssSyntaxComponent()});
}

CssSyntaxDefinition::CssSyntaxDefinition(
    std::vector<CssSyntaxComponent> components)
    : components_(std::move(components)) {
  DCHECK(!components_.empty());
}

CssSyntaxDefinition::CssSyntaxDefinition(const CssSyntaxDefinition&) = default;
CssSyntaxDefinition& CssSyntaxDefinition::operator=(
    const CssSyntaxDefinition&) = default;
CssSyntaxDefinition::CssSyntaxDefinition(CssSyntaxDefinition&&) = default;
CssSyntaxDefinition& CssSyntaxDefinition::operator=(CssSyntaxDefinition&&) =
    default;
CssSyntaxDefinition::~CssSyntaxDefinition() = default;

bool CssSyntaxDefinition::IsUniversal() const {
  return components_.size() == 1 &&
         components_.front().type == CssSyntaxType::kTokenStream;
}

bool CssSyntaxDefinition::ContainsUrlComponent() const {
  return std::ranges::contains(components_, CssSyntaxType::kUrl,
                               &CssSyntaxComponent::type);
}

std::u16string CssSyntaxDefinition::ToString() const {
  std::u16string text;
  for (const CssSyntaxComponent& component : components_) {
    if (!text.empty()) {
      text += u" | ";
    }
    text += component.ToString();
  }
  return text;
}

}  // namespace mitto
