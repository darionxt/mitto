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
// The CSS namespace: a static method for each of its members that has
// behaviour, which the bindings call, as Blink calls its CSS class and the
// classes that its partial namespaces name with [ImplementedAs]. Those of a
// partial namespace come here too, each beside the others of its file, so
// that a member gets its behaviour from a method here and its name in the
// namespace's entry in native/bindings/interfaces.gni. Its other members are
// Known Gaps.
//
// Upstream: third_party/blink/renderer/core/css/cssom/css_unit_values.h
// Upstream: third_party/blink/renderer/core/css/dom_window_css.cc
// Upstream: third_party/blink/renderer/core/css/property_registration.cc
// Upstream: third_party/blink/renderer/core/highlight/css_highlight_registry.cc

#ifndef MITTO_DOM_CSS_H_
#define MITTO_DOM_CSS_H_

#include <string>

#include "base/memory/scoped_refptr.h"

namespace mitto {

class CSSUnitValue;
class CssParserContext;
class HighlightRegistry;

namespace bindings {
class ExceptionState;
struct PropertyDefinition;
}  // namespace bindings

class CSS final {
 public:
  // Blink's CSSParserContext of an ExecutionContext: that of the document of
  // the current realm's window, in the standard mode whatever the document's,
  // in which CSS.supports() and the Typed OM parse.
  static scoped_refptr<const CssParserContext> CurrentParserContext();

  CSS() = delete;

  // Whether Chrome has the property and it takes the value, which
  // `!important` may not end, and whether a condition of @supports is true.
  static bool Supports(const std::u16string& property,
                       const std::u16string& value);
  static bool Supports(const std::u16string& condition_text);

  // The string as CSS writes an identifier:
  // https://drafts.csswg.org/cssom/#serialize-an-identifier
  static std::u16string Escape(const std::u16string& ident);

  // CSS.highlights, of the partial namespace of the CSS Custom Highlight API:
  // the current window's registry, as Blink's
  // CSSHighlightRegistry::highlights() gives it.
  static HighlightRegistry* Highlights();

  // CSS.registerProperty(), of the partial namespace of the Properties and
  // Values API, in the current window's document, as Blink's
  // PropertyRegistration::registerProperty():
  // https://drafts.css-houdini.org/css-properties-values-api-1/#the-registerproperty-function
  static void RegisterProperty(const bindings::PropertyDefinition& definition,
                               bindings::ExceptionState& exception_state);

  // The numeric factory functions of the CSS Typed OM, a value in each unit, as
  // Blink's CSSUnitValues has them:
  // https://drafts.css-houdini.org/css-typed-om-1/#numeric-factory
  static CSSUnitValue* Number(double value);
  static CSSUnitValue* Percent(double value);
  static CSSUnitValue* Cap(double value);
  static CSSUnitValue* Ch(double value);
  static CSSUnitValue* Cm(double value);
  static CSSUnitValue* Cqb(double value);
  static CSSUnitValue* Cqh(double value);
  static CSSUnitValue* Cqi(double value);
  static CSSUnitValue* Cqmax(double value);
  static CSSUnitValue* Cqmin(double value);
  static CSSUnitValue* Cqw(double value);
  static CSSUnitValue* Deg(double value);
  static CSSUnitValue* Dpcm(double value);
  static CSSUnitValue* Dpi(double value);
  static CSSUnitValue* Dppx(double value);
  static CSSUnitValue* Dvb(double value);
  static CSSUnitValue* Dvh(double value);
  static CSSUnitValue* Dvi(double value);
  static CSSUnitValue* Dvmax(double value);
  static CSSUnitValue* Dvmin(double value);
  static CSSUnitValue* Dvw(double value);
  static CSSUnitValue* Em(double value);
  static CSSUnitValue* Ex(double value);
  static CSSUnitValue* Fr(double value);
  static CSSUnitValue* Grad(double value);
  static CSSUnitValue* Hz(double value);
  static CSSUnitValue* Ic(double value);
  static CSSUnitValue* In(double value);
  static CSSUnitValue* KHz(double value);
  static CSSUnitValue* Lh(double value);
  static CSSUnitValue* Lvb(double value);
  static CSSUnitValue* Lvh(double value);
  static CSSUnitValue* Lvi(double value);
  static CSSUnitValue* Lvmax(double value);
  static CSSUnitValue* Lvmin(double value);
  static CSSUnitValue* Lvw(double value);
  static CSSUnitValue* Mm(double value);
  static CSSUnitValue* Ms(double value);
  static CSSUnitValue* Pc(double value);
  static CSSUnitValue* Pt(double value);
  static CSSUnitValue* Px(double value);
  static CSSUnitValue* Q(double value);
  static CSSUnitValue* Rad(double value);
  static CSSUnitValue* Rcap(double value);
  static CSSUnitValue* Rch(double value);
  static CSSUnitValue* Rem(double value);
  static CSSUnitValue* Rex(double value);
  static CSSUnitValue* Ric(double value);
  static CSSUnitValue* Rlh(double value);
  static CSSUnitValue* S(double value);
  static CSSUnitValue* Svb(double value);
  static CSSUnitValue* Svh(double value);
  static CSSUnitValue* Svi(double value);
  static CSSUnitValue* Svmax(double value);
  static CSSUnitValue* Svmin(double value);
  static CSSUnitValue* Svw(double value);
  static CSSUnitValue* Turn(double value);
  static CSSUnitValue* Vb(double value);
  static CSSUnitValue* Vh(double value);
  static CSSUnitValue* Vi(double value);
  static CSSUnitValue* Vmax(double value);
  static CSSUnitValue* Vmin(double value);
  static CSSUnitValue* Vw(double value);
  static CSSUnitValue* X(double value);
};

}  // namespace mitto

#endif  // MITTO_DOM_CSS_H_
