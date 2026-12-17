// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the conditions of if() test, but for style(), which is as in @container:
// https://drafts.csswg.org/css-values-5/#if-notation
//
// Nothing writes one back, since a value with if() in it keeps its text.
//
// Upstream: third_party/blink/renderer/core/css/if_condition.h
// Upstream: third_party/blink/renderer/core/css/if_condition.cc

#ifndef MITTO_CSS_IF_CONDITION_H_
#define MITTO_CSS_IF_CONDITION_H_

#include <memory>
#include <string>

#include "mitto/css/media_query.h"

namespace mitto {

// media( <media-feature> | <media-condition> )
class IfTestMedia final : public ConditionalExpNode {
 public:
  explicit IfTestMedia(std::unique_ptr<ConditionalExpNode> condition);
  ~IfTestMedia() override;

  KleeneValue Evaluate(ConditionalExpNodeVisitor& visitor) const override;
  void SerializeTo(std::u16string& builder) const override;
  bool ContainsUnknown() const override;

 private:
  const std::unique_ptr<MediaQuerySet> query_set_;
};

// supports( <supports-condition> | <declaration> ), whose answer is known as it
// parses.
class IfTestSupports final : public ConditionalExpNode {
 public:
  explicit IfTestSupports(bool result) : result_(result) {}

  KleeneValue Evaluate(ConditionalExpNodeVisitor& visitor) const override;
  void SerializeTo(std::u16string& builder) const override;
  bool ContainsUnknown() const override;

 private:
  const bool result_;
};

class IfConditionElse final : public ConditionalExpNode {
 public:
  KleeneValue Evaluate(ConditionalExpNodeVisitor& visitor) const override;
  void SerializeTo(std::u16string& builder) const override;
  bool ContainsUnknown() const override;
};

}  // namespace mitto

#endif  // MITTO_CSS_IF_CONDITION_H_
