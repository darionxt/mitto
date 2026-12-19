// Copyright (C) 2013 Google Inc. All rights reserved.
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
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
// The computed values of what has a syntax instead of a property: registered
// custom properties, type() in attr(), and the arguments and results of
// functions.
//
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.cc
// Upstream: third_party/blink/renderer/core/css/resolver/style_builder_converter.h

#ifndef MITTO_STYLE_REGISTERED_VALUE_H_
#define MITTO_STYLE_REGISTERED_VALUE_H_

#include "base/memory/scoped_refptr.h"

namespace mitto {

class CssParserContext;
class CssValue;
class CssVariableData;
struct ColorContext;

// `value` is one that CssSyntaxDefinition::Parse() gave, whose URLs are
// relative to that of `parser_context`, if it is not null.
// https://drafts.css-houdini.org/css-properties-values-api-1/#calculation-of-computed-values
scoped_refptr<const CssValue> ComputeRegisteredValue(
    const CssValue& value,
    const ColorContext& context,
    const CssParserContext* parser_context);

// What var() puts in for a computed value, whose lengths are in pixels, so that
// they mean the same wherever they go, or null for one that is too long.
// https://drafts.css-houdini.org/css-properties-values-api-1/#substitution
scoped_refptr<const CssVariableData> RegisteredVariableData(
    const CssValue& value,
    bool is_animation_tainted,
    bool is_attr_tainted);

}  // namespace mitto

#endif  // MITTO_STYLE_REGISTERED_VALUE_H_
