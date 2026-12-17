// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2006, 2010, 2012 Apple Inc. All rights reserved.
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
//
// CSS Media Query
//
// Copyright (C) 2005, 2006 Kimmo Kinnunen <kimmo.t.kinnunen@nokia.com>.
// Copyright (C) 2010 Nokia Corporation and/or its subsidiary(-ies).
//
// Copyright (C) 2006 Kimmo Kinnunen <kimmo.t.kinnunen@nokia.com>.
// Copyright (C) 2013 Apple Inc. All rights reserved.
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
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A list of media queries, their conditions and their media features, as
// Blink's MediaQuerySet, MediaQuery, ConditionalExpNode and MediaQueryExp
// hold and write them:
// https://drafts.csswg.org/mediaqueries-5/
//
// Upstream: third_party/blink/renderer/core/css/media_list.cc
// Upstream: third_party/blink/renderer/core/css/media_query.cc
// Upstream: third_party/blink/renderer/core/css/media_query_exp.cc
// Upstream: third_party/blink/renderer/core/css/conditional_exp_node.cc

#ifndef MITTO_CSS_MEDIA_QUERY_H_
#define MITTO_CSS_MEDIA_QUERY_H_

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_unparsed_declaration_value.h"
#include "mitto/css/css_value.h"

namespace mitto {

// Three-valued logic, which <general-enclosed> needs: a condition that Chrome
// does not know is unknown, and so is "not" of it.
enum class KleeneValue {
  kTrue,
  kFalse,
  kUnknown,
};

// What a media feature compares with: a value, a ratio, a keyword, or, only in
// @container and if(), any other CSS value.
class MediaQueryExpValue {
 public:
  enum class Type {
    kInvalid,
    kValue,
    kRatio,
    kId,
    kCssValue,
  };

  // The value of a custom property in style(), or of `fallback` in anchored().
  static MediaQueryExpValue FromCssValue(scoped_refptr<const CssValue> value);

  MediaQueryExpValue();
  explicit MediaQueryExpValue(scoped_refptr<const CssPrimitiveValue> value);
  MediaQueryExpValue(scoped_refptr<const CssPrimitiveValue> numerator,
                     scoped_refptr<const CssPrimitiveValue> denominator);
  // A keyword, in lower case.
  explicit MediaQueryExpValue(std::u16string id);
  MediaQueryExpValue(const MediaQueryExpValue&);
  MediaQueryExpValue& operator=(const MediaQueryExpValue&);
  ~MediaQueryExpValue();

  bool IsValid() const { return type_ != Type::kInvalid; }
  bool IsId() const { return type_ == Type::kId; }
  bool IsValue() const { return type_ == Type::kValue; }
  bool IsRatio() const { return type_ == Type::kRatio; }
  bool IsCssValue() const { return type_ == Type::kCssValue; }
  bool IsNumber() const { return IsValue() && value_->IsNumber(); }
  bool IsResolution() const { return IsValue() && value_->IsResolution(); }
  bool IsDotsPerCentimeter() const;

  const std::u16string& Id() const { return id_; }
  const CssValue& GetCssValue() const;
  double Value(const CssLengthResolver& resolver) const;
  double Numerator(const CssLengthResolver& resolver) const;
  double Denominator(const CssLengthResolver& resolver) const;
  std::u16string CssText() const;

 private:
  Type type_ = Type::kInvalid;
  scoped_refptr<const CssPrimitiveValue> value_;
  scoped_refptr<const CssPrimitiveValue> denominator_;
  std::u16string id_;
  scoped_refptr<const CssValue> css_value_;
};

enum class MediaQueryOperator {
  kNone,
  kEq,
  kLt,
  kLe,
  kGt,
  kGe,
};

struct MediaQueryExpComparison {
  MediaQueryExpComparison();
  explicit MediaQueryExpComparison(
      MediaQueryExpValue value,
      MediaQueryOperator op = MediaQueryOperator::kNone);
  MediaQueryExpComparison(const MediaQueryExpComparison&);
  MediaQueryExpComparison& operator=(const MediaQueryExpComparison&);
  ~MediaQueryExpComparison();

  bool IsValid() const { return value.IsValid(); }

  MediaQueryExpValue value;
  MediaQueryOperator op = MediaQueryOperator::kNone;
};

// The comparisons of a media feature: `right` alone for (width: 10px) and
// (width < 10px), `left` alone for (10px < width), and both for
// (10px < width < 20px).
struct MediaQueryExpBounds {
  MediaQueryExpBounds();
  explicit MediaQueryExpBounds(MediaQueryExpComparison right);
  MediaQueryExpBounds(MediaQueryExpComparison left,
                      MediaQueryExpComparison right);
  MediaQueryExpBounds(const MediaQueryExpBounds&);
  MediaQueryExpBounds& operator=(const MediaQueryExpBounds&);
  ~MediaQueryExpBounds();

  bool IsRange() const {
    return left.op != MediaQueryOperator::kNone ||
           right.op != MediaQueryOperator::kNone;
  }

  MediaQueryExpComparison left;
  MediaQueryExpComparison right;
};

// A media feature and its bounds.
struct MediaQueryExp {
  MediaQueryExp();
  MediaQueryExp(std::u16string feature, MediaQueryExpBounds bounds);
  MediaQueryExp(scoped_refptr<const CssUnparsedDeclarationValue> reference,
                MediaQueryExpBounds bounds);
  MediaQueryExp(const MediaQueryExp&);
  MediaQueryExp& operator=(const MediaQueryExp&);
  ~MediaQueryExp();

  std::u16string Serialize() const;

  // Its name, in lower case, or the custom property that style() tests, as it
  // was written.
  std::u16string feature;
  // What a range in style() is about, such as `--a * 2` in
  // style(1px < --a * 2 < 10px), which then has no `feature`:
  // https://drafts.csswg.org/css-conditional-5/#typedef-style-range
  scoped_refptr<const CssUnparsedDeclarationValue> reference;
  MediaQueryExpBounds bounds;
};

class ConditionalExpNode;
class MediaQuerySet;

// What the tests of a condition evaluate to.
class ConditionalExpNodeVisitor {
 public:
  virtual ~ConditionalExpNodeVisitor() = default;
  virtual KleeneValue EvaluateFeature(const MediaQueryExp& exp) = 0;
  // media() in if().
  virtual KleeneValue EvaluateMediaQuerySet(const MediaQuerySet& query_set);
};

class ConditionalExpNode {
 public:
  virtual ~ConditionalExpNode() = default;

  virtual KleeneValue Evaluate(ConditionalExpNodeVisitor& visitor) const = 0;
  virtual void SerializeTo(std::u16string& builder) const = 0;
  // Whether the condition has a <general-enclosed> anywhere in it.
  virtual bool ContainsUnknown() const = 0;
  std::u16string Serialize() const;

  // Each returns nullptr if an operand is nullptr, as Blink's do.
  static std::unique_ptr<ConditionalExpNode> Feature(MediaQueryExp exp);
  static std::unique_ptr<ConditionalExpNode> Unknown(std::u16string text);
  static std::unique_ptr<ConditionalExpNode> Not(
      std::unique_ptr<ConditionalExpNode> operand);
  static std::unique_ptr<ConditionalExpNode> Nested(
      std::unique_ptr<ConditionalExpNode> operand);
  // A test in a function of @container or if(), such as style().
  static std::unique_ptr<ConditionalExpNode> Function(
      std::unique_ptr<ConditionalExpNode> operand,
      std::u16string name);
  static std::unique_ptr<ConditionalExpNode> And(
      std::unique_ptr<ConditionalExpNode> left,
      std::unique_ptr<ConditionalExpNode> right);
  static std::unique_ptr<ConditionalExpNode> Or(
      std::unique_ptr<ConditionalExpNode> left,
      std::unique_ptr<ConditionalExpNode> right);
};

class MediaQuery : public base::RefCounted<MediaQuery> {
 public:
  enum class RestrictorType {
    kOnly,
    kNot,
    kNone,
  };

  // not all, which a query that does not parse becomes.
  static scoped_refptr<const MediaQuery> CreateNotAll();

  MediaQuery(RestrictorType restrictor,
             std::u16string media_type,
             std::unique_ptr<ConditionalExpNode> exp_node);
  MediaQuery(const MediaQuery&) = delete;
  MediaQuery& operator=(const MediaQuery&) = delete;

  RestrictorType Restrictor() const { return restrictor_; }
  // In lower case.
  const std::u16string& MediaType() const { return media_type_; }
  const ConditionalExpNode* ExpNode() const { return exp_node_.get(); }
  // https://drafts.csswg.org/cssom/#serialize-a-media-query
  std::u16string CssText() const;

 private:
  friend class base::RefCounted<MediaQuery>;
  ~MediaQuery();

  RestrictorType restrictor_;
  std::u16string media_type_;
  std::unique_ptr<ConditionalExpNode> exp_node_;
};

class MediaQuerySet {
 public:
  MediaQuerySet();
  explicit MediaQuerySet(std::vector<scoped_refptr<const MediaQuery>> queries);
  MediaQuerySet(const MediaQuerySet&) = delete;
  MediaQuerySet& operator=(const MediaQuerySet&) = delete;
  ~MediaQuerySet();

  const std::vector<scoped_refptr<const MediaQuery>>& Queries() const {
    return queries_;
  }
  // https://drafts.csswg.org/cssom/#serialize-a-media-query-list
  std::u16string MediaText() const;

 private:
  std::vector<scoped_refptr<const MediaQuery>> queries_;
};

}  // namespace mitto

#endif  // MITTO_CSS_MEDIA_QUERY_H_
