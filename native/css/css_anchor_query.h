// Copyright (C) 2011, 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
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
// anchor() or anchor-size() in a math expression.
//
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.h

#ifndef MITTO_CSS_CSS_ANCHOR_QUERY_H_
#define MITTO_CSS_CSS_ANCHOR_QUERY_H_

#include <string>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_math_type.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssLengthResolver;

// https://drafts.csswg.org/css-anchor-position-1/#anchor-pos
// https://drafts.csswg.org/css-anchor-position-1/#anchor-size-fn
struct CssAnchorQuery : public base::RefCounted<CssAnchorQuery> {
  enum class Type {
    kAnchor,
    kAnchorSize,
  };

  CssAnchorQuery(Type type,
                 scoped_refptr<const CssValue> anchor_specifier,
                 scoped_refptr<const CssValue> value,
                 scoped_refptr<const CssPrimitiveValue> fallback);
  CssAnchorQuery(const CssAnchorQuery&) = delete;
  CssAnchorQuery& operator=(const CssAnchorQuery&) = delete;

  bool operator==(const CssAnchorQuery& other) const;

  CssCalcCategory Category() const;
  std::u16string CssText() const;
  // The length in pixels, with the zoom in them, or nullopt where the query is
  // invalid, so that its fallback counts.
  std::optional<double> Evaluate(const CssLengthResolver& resolver) const;

  const Type type;
  // The anchor's name, or null for the default anchor.
  const scoped_refptr<const CssValue> anchor_specifier;
  // The side or size asked for, which anchor-size() can leave out.
  const scoped_refptr<const CssValue> value;
  // What stands in where the query is invalid, or null.
  const scoped_refptr<const CssPrimitiveValue> fallback;

 private:
  friend class base::RefCounted<CssAnchorQuery>;

  ~CssAnchorQuery();
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_ANCHOR_QUERY_H_
