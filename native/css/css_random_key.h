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
// Which random() values are the same one.
//
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.h

#ifndef MITTO_CSS_CSS_RANDOM_KEY_H_
#define MITTO_CSS_CSS_RANDOM_KEY_H_

#include <optional>
#include <string>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_primitive_value.h"

namespace mitto {

class CssLengthResolver;
class CssParserContext;
class CssParserLocalContext;
class CssTokenStream;

// As Blink's RandomCacheKey.
// https://drafts.csswg.org/css-values-5/#typedef-random-value-sharing
class CssRandomKey : public base::RefCounted<CssRandomKey> {
 public:
  // Parses <random-value-sharing>, or returns null and consumes nothing that
  // the caller goes on with, as Blink has it.
  static scoped_refptr<const CssRandomKey> Consume(
      CssTokenStream& stream,
      const CssParserContext& context,
      CssParserLocalContext& local_context);
  // The key of a random() that names none, which goes by its property and its
  // place in the value.
  static scoped_refptr<const CssRandomKey> Auto(
      const CssParserLocalContext& local_context);

  explicit CssRandomKey(scoped_refptr<const CssPrimitiveValue> fixed);
  CssRandomKey(std::u16string ident,
               bool is_element_scoped,
               std::u16string ua_ident);
  CssRandomKey(const CssRandomKey&) = delete;
  CssRandomKey& operator=(const CssRandomKey&) = delete;

  bool operator==(const CssRandomKey& other) const;

  // The number that `fixed` gives, or null.
  const CssPrimitiveValue* fixed() const { return fixed_.get(); }
  // The author's name and the browser's own one, each empty if there is none.
  const std::u16string& ident() const { return ident_; }
  const std::u16string& ua_ident() const { return ua_ident_; }
  // Whether each element has a value of its own.
  bool IsElementScoped() const { return is_element_scoped_; }

  std::u16string CssText() const;

  // The number from 0 up to 1 that the random() goes by: the author's, or the
  // one that `resolver` has for the element. nullopt if neither is there, as
  // without a resolver.
  std::optional<double> BaseValue(const CssLengthResolver* resolver) const;

 private:
  friend class base::RefCounted<CssRandomKey>;

  ~CssRandomKey();

  const scoped_refptr<const CssPrimitiveValue> fixed_;
  const std::u16string ident_;
  const std::u16string ua_ident_;
  const bool is_element_scoped_ = false;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_RANDOM_KEY_H_
