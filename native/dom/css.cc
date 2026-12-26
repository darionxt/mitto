// Copyright 2021 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2012 Motorola Mobility Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following disclaimer in
//    the documentation and/or other materials provided with the distribution.
// 3. Neither the name of Motorola Mobility Inc. nor the names of its
//    contributors may be used to endorse or promote products derived from this
//    software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_unit_values.h
// Upstream: third_party/blink/renderer/core/css/dom_window_css.cc
// Upstream: third_party/blink/renderer/core/css/property_registration.cc
// Upstream: third_party/blink/renderer/core/highlight/css_highlight_registry.cc

#include "mitto/dom/css.h"

#include <optional>
#include <string>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_variable_parser.h"
#include "mitto/css/property_registration.h"
#include "mitto/css/property_registry.h"
#include "mitto/dom/cssom/css_unit_value.h"
#include "mitto/dom/document.h"
#include "mitto/dom/highlight_registry.h"
#include "mitto/dom/paint_worklet.h"
#include "mitto/dom/style_invalidation.h"
#include "mitto/dom/style_version.h"
#include "mitto/dom/window.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

// Blink's CSSParserContext of the document of the current realm's window, in
// the standard mode, which CSS.supports() parses in whatever the document's.
scoped_refptr<const CssParserContext> CurrentParserContext() {
  const Window& window = Window::Current();
  const Document& document = window.GetDocument();
  CssParserContext::Options options;
  options.features =
      bindings::PerIsolateData::From(v8::Isolate::GetCurrent())->features();
  options.base_url = document.BaseUrl();
  options.is_html_document = document.IsHTMLDocument();
  options.is_secure_context = window.IsSecureContext();
  return base::MakeRefCounted<CssParserContext>(std::move(options));
}

}  // namespace

// static
bool CSS::Supports(const std::u16string& property,
                   const std::u16string& value) {
  const scoped_refptr<const CssParserContext> context = CurrentParserContext();
  const CssPropertyId unresolved_property =
      UnresolvedCssPropertyId(property, context->features());
  if (unresolved_property == CssPropertyId::kInvalid) {
    return false;
  }
  const auto declaration = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kHtmlStandardMode);
  const MutableCssPropertyValueSet::SetResult result =
      unresolved_property == CssPropertyId::kVariable
          ? ParseCssValueForCustomProperty(*declaration, u"--valid", value,
                                           /*important=*/false, *context,
                                           /*is_animation_tainted=*/false)
          : ParseCssValue(*declaration, unresolved_property, value,
                          /*important=*/false, *context);
  return result != MutableCssPropertyValueSet::SetResult::kParseError;
}

// static
bool CSS::Supports(const std::u16string& condition_text) {
  return ParseCssSupportsCondition(condition_text, *CurrentParserContext());
}

// static
std::u16string CSS::Escape(const std::u16string& ident) {
  std::u16string result;
  SerializeIdentifier(ident, result);
  return result;
}

// static
HighlightRegistry* CSS::Highlights() {
  // The window of the current realm, the namespace object's, as Blink's
  // ScriptState gives it, which a saved CSS of another window keeps.
  return HighlightRegistry::From(Window::Current());
}

Worklet* CSS::PaintWorklet() {
  return Window::Current().PaintWorklet();
}

// static
void CSS::RegisterProperty(const bindings::PropertyDefinition& definition,
                           bindings::ExceptionState& exception_state) {
  // Both members are required, so a converted dictionary has them.
  const std::u16string& name = *definition.name;
  if (!CssVariableParser::IsValidVariableName(name)) {
    exception_state.ThrowDOMException(
        "SyntaxError", "Custom property names must start with '--'.");
    return;
  }
  Document& document = Window::Current().GetDocument();
  PropertyRegistry& registry = document.EnsurePropertyRegistry();
  if (registry.IsInRegisteredPropertySet(name)) {
    exception_state.ThrowDOMException(
        "InvalidModificationError",
        "The name provided has already been registered.");
    return;
  }
  const scoped_refptr<const CssParserContext> context =
      document.ElementSheetParserContext();
  std::optional<CssSyntaxDefinition> syntax =
      CssSyntaxDefinition::FromString(definition.syntax, context->features());
  if (!syntax) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        "The syntax provided is not a valid custom property syntax.");
    return;
  }
  scoped_refptr<const CssValue> initial;
  if (definition.initial_value) {
    CssParserLocalContext local_context{CssPropertyName(name),
                                        CssPropertyId::kInvalid};
    initial = syntax->Parse(
        *definition.initial_value,
        *context->WithMode(document.InQuirksMode()
                               ? CssParserMode::kHtmlQuirksMode
                               : CssParserMode::kHtmlStandardMode),
        local_context);
    if (!initial) {
      exception_state.ThrowDOMException(
          "SyntaxError",
          "The initial value provided does not parse for the given syntax.");
      return;
    }
    if (!initial->IsComputationallyIndependent()) {
      exception_state.ThrowDOMException(
          "SyntaxError",
          "The initial value provided is not computationally independent.");
      return;
    }
  } else if (!syntax->IsUniversal()) {
    exception_state.ThrowDOMException(
        "SyntaxError",
        "An initial value must be provided if the syntax is not '*'");
    return;
  }
  registry.RegisterProperty(
      name, base::MakeRefCounted<PropertyRegistration>(
                *std::move(syntax), *definition.inherits, std::move(initial)));
  // PropertyRegistryChanged(): every style of this document alone.
  RunStyleChangeCallbacks();
  style_invalidation::DidChangeDocument(document);
}

// static
CSSUnitValue* CSS::Number(double value) {
  return CSSUnitValue::Create(value, CssUnit::kNumber);
}

// static
CSSUnitValue* CSS::Percent(double value) {
  return CSSUnitValue::Create(value, CssUnit::kPercentage);
}

// static
CSSUnitValue* CSS::Cap(double value) {
  return CSSUnitValue::Create(value, CssUnit::kCaps);
}

// static
CSSUnitValue* CSS::Ch(double value) {
  return CSSUnitValue::Create(value, CssUnit::kChs);
}

// static
CSSUnitValue* CSS::Cm(double value) {
  return CSSUnitValue::Create(value, CssUnit::kCentimeters);
}

// static
CSSUnitValue* CSS::Cqb(double value) {
  return CSSUnitValue::Create(value, CssUnit::kContainerBlockSize);
}

// static
CSSUnitValue* CSS::Cqh(double value) {
  return CSSUnitValue::Create(value, CssUnit::kContainerHeight);
}

// static
CSSUnitValue* CSS::Cqi(double value) {
  return CSSUnitValue::Create(value, CssUnit::kContainerInlineSize);
}

// static
CSSUnitValue* CSS::Cqmax(double value) {
  return CSSUnitValue::Create(value, CssUnit::kContainerMax);
}

// static
CSSUnitValue* CSS::Cqmin(double value) {
  return CSSUnitValue::Create(value, CssUnit::kContainerMin);
}

// static
CSSUnitValue* CSS::Cqw(double value) {
  return CSSUnitValue::Create(value, CssUnit::kContainerWidth);
}

// static
CSSUnitValue* CSS::Deg(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDegrees);
}

// static
CSSUnitValue* CSS::Dpcm(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDotsPerCentimeter);
}

// static
CSSUnitValue* CSS::Dpi(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDotsPerInch);
}

// static
CSSUnitValue* CSS::Dppx(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDotsPerPixel);
}

// static
CSSUnitValue* CSS::Dvb(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDynamicViewportBlockSize);
}

// static
CSSUnitValue* CSS::Dvh(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDynamicViewportHeight);
}

// static
CSSUnitValue* CSS::Dvi(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDynamicViewportInlineSize);
}

// static
CSSUnitValue* CSS::Dvmax(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDynamicViewportMax);
}

// static
CSSUnitValue* CSS::Dvmin(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDynamicViewportMin);
}

// static
CSSUnitValue* CSS::Dvw(double value) {
  return CSSUnitValue::Create(value, CssUnit::kDynamicViewportWidth);
}

// static
CSSUnitValue* CSS::Em(double value) {
  return CSSUnitValue::Create(value, CssUnit::kEms);
}

// static
CSSUnitValue* CSS::Ex(double value) {
  return CSSUnitValue::Create(value, CssUnit::kExs);
}

// static
CSSUnitValue* CSS::Fr(double value) {
  return CSSUnitValue::Create(value, CssUnit::kFlex);
}

// static
CSSUnitValue* CSS::Grad(double value) {
  return CSSUnitValue::Create(value, CssUnit::kGradians);
}

// static
CSSUnitValue* CSS::Hz(double value) {
  return CSSUnitValue::Create(value, CssUnit::kHertz);
}

// static
CSSUnitValue* CSS::Ic(double value) {
  return CSSUnitValue::Create(value, CssUnit::kIcs);
}

// static
CSSUnitValue* CSS::In(double value) {
  return CSSUnitValue::Create(value, CssUnit::kInches);
}

// static
CSSUnitValue* CSS::KHz(double value) {
  return CSSUnitValue::Create(value, CssUnit::kKilohertz);
}

// static
CSSUnitValue* CSS::Lh(double value) {
  return CSSUnitValue::Create(value, CssUnit::kLhs);
}

// static
CSSUnitValue* CSS::Lvb(double value) {
  return CSSUnitValue::Create(value, CssUnit::kLargeViewportBlockSize);
}

// static
CSSUnitValue* CSS::Lvh(double value) {
  return CSSUnitValue::Create(value, CssUnit::kLargeViewportHeight);
}

// static
CSSUnitValue* CSS::Lvi(double value) {
  return CSSUnitValue::Create(value, CssUnit::kLargeViewportInlineSize);
}

// static
CSSUnitValue* CSS::Lvmax(double value) {
  return CSSUnitValue::Create(value, CssUnit::kLargeViewportMax);
}

// static
CSSUnitValue* CSS::Lvmin(double value) {
  return CSSUnitValue::Create(value, CssUnit::kLargeViewportMin);
}

// static
CSSUnitValue* CSS::Lvw(double value) {
  return CSSUnitValue::Create(value, CssUnit::kLargeViewportWidth);
}

// static
CSSUnitValue* CSS::Mm(double value) {
  return CSSUnitValue::Create(value, CssUnit::kMillimeters);
}

// static
CSSUnitValue* CSS::Ms(double value) {
  return CSSUnitValue::Create(value, CssUnit::kMilliseconds);
}

// static
CSSUnitValue* CSS::Pc(double value) {
  return CSSUnitValue::Create(value, CssUnit::kPicas);
}

// static
CSSUnitValue* CSS::Pt(double value) {
  return CSSUnitValue::Create(value, CssUnit::kPoints);
}

// static
CSSUnitValue* CSS::Px(double value) {
  return CSSUnitValue::Create(value, CssUnit::kPixels);
}

// static
CSSUnitValue* CSS::Q(double value) {
  return CSSUnitValue::Create(value, CssUnit::kQuarterMillimeters);
}

// static
CSSUnitValue* CSS::Rad(double value) {
  return CSSUnitValue::Create(value, CssUnit::kRadians);
}

// static
CSSUnitValue* CSS::Rcap(double value) {
  return CSSUnitValue::Create(value, CssUnit::kRcaps);
}

// static
CSSUnitValue* CSS::Rch(double value) {
  return CSSUnitValue::Create(value, CssUnit::kRchs);
}

// static
CSSUnitValue* CSS::Rem(double value) {
  return CSSUnitValue::Create(value, CssUnit::kRems);
}

// static
CSSUnitValue* CSS::Rex(double value) {
  return CSSUnitValue::Create(value, CssUnit::kRexs);
}

// static
CSSUnitValue* CSS::Ric(double value) {
  return CSSUnitValue::Create(value, CssUnit::kRics);
}

// static
CSSUnitValue* CSS::Rlh(double value) {
  return CSSUnitValue::Create(value, CssUnit::kRlhs);
}

// static
CSSUnitValue* CSS::S(double value) {
  return CSSUnitValue::Create(value, CssUnit::kSeconds);
}

// static
CSSUnitValue* CSS::Svb(double value) {
  return CSSUnitValue::Create(value, CssUnit::kSmallViewportBlockSize);
}

// static
CSSUnitValue* CSS::Svh(double value) {
  return CSSUnitValue::Create(value, CssUnit::kSmallViewportHeight);
}

// static
CSSUnitValue* CSS::Svi(double value) {
  return CSSUnitValue::Create(value, CssUnit::kSmallViewportInlineSize);
}

// static
CSSUnitValue* CSS::Svmax(double value) {
  return CSSUnitValue::Create(value, CssUnit::kSmallViewportMax);
}

// static
CSSUnitValue* CSS::Svmin(double value) {
  return CSSUnitValue::Create(value, CssUnit::kSmallViewportMin);
}

// static
CSSUnitValue* CSS::Svw(double value) {
  return CSSUnitValue::Create(value, CssUnit::kSmallViewportWidth);
}

// static
CSSUnitValue* CSS::Turn(double value) {
  return CSSUnitValue::Create(value, CssUnit::kTurns);
}

// static
CSSUnitValue* CSS::Vb(double value) {
  return CSSUnitValue::Create(value, CssUnit::kViewportBlockSize);
}

// static
CSSUnitValue* CSS::Vh(double value) {
  return CSSUnitValue::Create(value, CssUnit::kViewportHeight);
}

// static
CSSUnitValue* CSS::Vi(double value) {
  return CSSUnitValue::Create(value, CssUnit::kViewportInlineSize);
}

// static
CSSUnitValue* CSS::Vmax(double value) {
  return CSSUnitValue::Create(value, CssUnit::kViewportMax);
}

// static
CSSUnitValue* CSS::Vmin(double value) {
  return CSSUnitValue::Create(value, CssUnit::kViewportMin);
}

// static
CSSUnitValue* CSS::Vw(double value) {
  return CSSUnitValue::Create(value, CssUnit::kViewportWidth);
}

// static
CSSUnitValue* CSS::X(double value) {
  return CSSUnitValue::Create(value, CssUnit::kX);
}

}  // namespace mitto
