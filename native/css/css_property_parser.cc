// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 - 2010  Torch Mobile (Beijing) Co. Ltd. All rights
// reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/css/css_property_parser.h"

#include <stddef.h>

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "mitto/css/css_at_rule_descriptor_parser.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_pending_substitution_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_parsing.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_variable_data.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/style_property_shorthand.h"

namespace mitto {

namespace {

using css_parsing_utils::IsImplicitProperty;

bool IsPropertyAllowedIn(const CssProperty& property,
                         CssDeclarationHolder holder) {
  switch (holder) {
    case CssDeclarationHolder::kStyle:
    case CssDeclarationHolder::kScope:
    case CssDeclarationHolder::kPage:
    case CssDeclarationHolder::kPageMargin:
      return true;
    case CssDeclarationHolder::kKeyframe:
      return property.Has(CssProperty::kValidForKeyframe);
    case CssDeclarationHolder::kPositionTry:
      return property.Has(CssProperty::kValidForPositionTry);
    case CssDeclarationHolder::kFontFace:
    case CssDeclarationHolder::kProperty:
    case CssDeclarationHolder::kCounterStyle:
    case CssDeclarationHolder::kFontPaletteValues:
    case CssDeclarationHolder::kViewTransition:
    case CssDeclarationHolder::kFunction:
      return false;
  }
}

void Truncate(std::vector<CssPropertyValue>& properties, size_t size) {
  properties.erase(properties.begin() + size, properties.end());
}

// A value that is a CSS-wide keyword and nothing more.
bool ParseCssWideKeyword(CssPropertyId property_id,
                         CssTokenStream& stream,
                         const CssParserContext& context,
                         std::vector<CssPropertyValue>& properties) {
  bool important = false;
  // Blink allows `!important` after the keyword wherever it stands, even in a
  // keyframe, where no other value may have it.
  scoped_refptr<const CssValue> value =
      CssPropertyParser::ConsumeCssWideKeyword(
          stream, context, /*allow_important_annotation=*/true, important);
  if (!value) {
    return false;
  }
  if (!ShorthandForProperty(property_id, context.features())
           .longhands.empty()) {
    css_parsing_utils::AddExpandedPropertyForValue(
        property_id, value, important, context.features(), properties);
    return true;
  }
  if (!CssProperty::Get(property_id).IsProperty()) {
    return false;
  }
  css_parsing_utils::AddProperty(property_id, CssPropertyId::kInvalid,
                                 std::move(value), important,
                                 IsImplicitProperty::kNotImplicit, properties);
  return true;
}

// A value by the grammar of its property.
bool ParseByGrammar(CssPropertyId unresolved_property,
                    bool allow_important_annotation,
                    CssTokenStream& stream,
                    const CssParserContext& context,
                    std::vector<CssPropertyValue>& properties) {
  const CssPropertyId property_id = ResolveCssPropertyId(unresolved_property);
  CssParserLocalContext local_context{CssPropertyName(unresolved_property),
                                      CssPropertyId::kInvalid};
  if (CssProperty::Get(property_id).IsShorthand()) {
    const size_t size_before = properties.size();
    local_context.SetCurrentShorthand(property_id);
    if (ParseShorthand(property_id, /*important=*/false, stream, context,
                       local_context, properties)) {
      const bool important = css_parsing_utils::MaybeConsumeImportant(
          stream, allow_important_annotation);
      if (stream.AtEnd()) {
        if (important) {
          for (size_t i = size_before; i < properties.size(); ++i) {
            properties[i].SetImportant();
          }
        }
        return true;
      }
    }
    Truncate(properties, size_before);
    return false;
  }
  scoped_refptr<const CssValue> value = css_parsing_utils::ParseLonghand(
      unresolved_property, context, local_context, stream);
  if (!value) {
    return false;
  }
  const bool important = css_parsing_utils::MaybeConsumeImportant(
      stream, allow_important_annotation);
  if (!stream.AtEnd()) {
    return false;
  }
  css_parsing_utils::AddProperty(property_id, CssPropertyId::kInvalid,
                                 std::move(value), important,
                                 IsImplicitProperty::kNotImplicit, properties);
  return true;
}

// A value with references in it, which stays text.
bool ParseWithReferences(CssPropertyId property_id,
                         CssTokenStream& stream,
                         const CssParserContext& context,
                         std::vector<CssPropertyValue>& properties) {
  bool important = false;
  // As with a keyword, `!important` may follow wherever the value stands.
  scoped_refptr<const CssVariableData> data =
      CssVariableParser::ConsumeUnparsedDeclaration(
          stream,
          {.allow_important_annotation = true,
           .must_contain_variable_reference = true,
           .restricted_value = true},
          important, context);
  if (!data) {
    return false;
  }
  if (property_id == CssPropertyId::kAnimation ||
      property_id == CssPropertyId::kAnimationName ||
      property_id == CssPropertyId::kTransition ||
      property_id == CssPropertyId::kTransitionDelay ||
      property_id == CssPropertyId::kTransitionDuration ||
      property_id == CssPropertyId::kAll) {
    context.DidUseAnimation();
  }
  auto value = base::MakeRefCounted<CssUnparsedDeclarationValue>(
      std::move(data), &context);
  if (CssProperty::Get(property_id).IsShorthand()) {
    css_parsing_utils::AddExpandedPropertyForValue(
        property_id,
        base::MakeRefCounted<CssPendingSubstitutionValue>(property_id,
                                                          std::move(value)),
        important, context.features(), properties);
  } else {
    css_parsing_utils::AddProperty(
        property_id, CssPropertyId::kInvalid, std::move(value), important,
        IsImplicitProperty::kNotImplicit, properties);
  }
  return true;
}

}  // namespace

// static
bool CssPropertyParser::ParseValue(CssPropertyId unresolved_property,
                                   bool allow_important_annotation,
                                   CssTokenStream& stream,
                                   const CssParserContext& context,
                                   std::vector<CssPropertyValue>& properties,
                                   CssDeclarationHolder holder) {
  stream.ConsumeWhitespace();
  stream.EnsureLookAhead();
  const CssPropertyId property_id = ResolveCssPropertyId(unresolved_property);
  if (holder == CssDeclarationHolder::kFontFace) {
    scoped_refptr<const CssValue> value =
        ParseFontFaceDescriptor(property_id, stream, context);
    if (!value) {
      return false;
    }
    css_parsing_utils::AddProperty(
        property_id, CssPropertyId::kInvalid, std::move(value),
        /*important=*/false, IsImplicitProperty::kNotImplicit, properties);
    return true;
  }
  if (ParseCssWideKeyword(property_id, stream, context, properties)) {
    return true;
  }
  const CssTokenStream::State savepoint = stream.Save();
  const size_t old_size = properties.size();
  const CssProperty& property = CssProperty::Get(property_id);
  // One that is only a descriptor is no property.
  if (!property.IsProperty() || !IsPropertyAllowedIn(property, holder)) {
    return false;
  }
  if (!ParseByGrammar(unresolved_property, allow_important_annotation, stream,
                      context, properties)) {
    stream.Restore(savepoint);
    if (!ParseWithReferences(property_id, stream, context, properties)) {
      return false;
    }
  }
  if (property_id == CssPropertyId::kScrollSnapType ||
      property_id == CssPropertyId::kScrollInitialTarget) {
    context.DidNameScrollSnapping();
  }
  if (std::any_of(properties.begin() + old_size, properties.end(),
                  [](const CssPropertyValue& parsed) {
                    return MayLockDisplay(parsed.PropertyId(), parsed.Value());
                  })) {
    context.DidNameDisplayLock();
  }
  return true;
}

// static
scoped_refptr<const CssValue> CssPropertyParser::ParseSingleValue(
    CssPropertyId unresolved_property,
    CssTokenStream& stream,
    const CssParserContext& context) {
  stream.ConsumeWhitespace();
  scoped_refptr<const CssValue> value =
      css_parsing_utils::ConsumeCssWideKeyword(stream, context);
  if (!value) {
    CssParserLocalContext local_context{CssPropertyName(unresolved_property),
                                        CssPropertyId::kInvalid};
    value = css_parsing_utils::ParseLonghand(unresolved_property, context,
                                             local_context, stream);
  }
  return stream.AtEnd() ? value : nullptr;
}

// static
std::vector<CssPropertyValue> CssPropertyParser::ParseFont(
    std::u16string_view text,
    const CssParserContext& context) {
  CssTokenStream stream(text);
  stream.ConsumeWhitespace();
  std::vector<CssPropertyValue> properties;
  if (!ParseByGrammar(CssPropertyId::kFont,
                      /*allow_important_annotation=*/false, stream, context,
                      properties)) {
    properties.clear();
  }
  return properties;
}

// static
scoped_refptr<const CssValue> CssPropertyParser::ConsumeCssWideKeyword(
    CssTokenStream& stream,
    const CssParserContext& context,
    bool allow_important_annotation,
    bool& important) {
  stream.EnsureLookAhead();
  const CssTokenStream::State savepoint = stream.Save();
  scoped_refptr<const CssValue> value =
      css_parsing_utils::ConsumeCssWideKeyword(stream, context);
  if (!value) {
    return nullptr;
  }
  important = css_parsing_utils::MaybeConsumeImportant(
      stream, allow_important_annotation);
  if (!stream.AtEnd()) {
    stream.Restore(savepoint);
    return nullptr;
  }
  return value;
}

bool MayLockDisplay(CssPropertyId property_id, const CssValue& value) {
  switch (property_id) {
    case CssPropertyId::kContentVisibility: {
      const CssValueId value_id =
          CssIdentifierValue::Is(value)
              ? static_cast<const CssIdentifierValue&>(value).value_id()
              : CssValueId::kInvalid;
      return value_id != CssValueId::kVisible &&
             value_id != CssValueId::kHidden;
    }
    case CssPropertyId::kContainIntrinsicWidth:
    case CssPropertyId::kContainIntrinsicHeight:
    case CssPropertyId::kContainIntrinsicInlineSize:
    case CssPropertyId::kContainIntrinsicBlockSize:
      // `none`, or a length alone.
      return !CssIdentifierValue::Is(value) && !CssPrimitiveValue::Is(value);
    default:
      return false;
  }
}

}  // namespace mitto
