// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/if_condition.h"

#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"

namespace mitto {

namespace {

std::unique_ptr<MediaQuerySet> QuerySetOf(
    std::unique_ptr<ConditionalExpNode> condition) {
  std::vector<scoped_refptr<const MediaQuery>> queries;
  queries.push_back(base::MakeRefCounted<MediaQuery>(
      MediaQuery::RestrictorType::kNone, u"all", std::move(condition)));
  return std::make_unique<MediaQuerySet>(std::move(queries));
}

}  // namespace

IfTestMedia::IfTestMedia(std::unique_ptr<ConditionalExpNode> condition)
    : query_set_(QuerySetOf(std::move(condition))) {}

IfTestMedia::~IfTestMedia() = default;

KleeneValue IfTestMedia::Evaluate(ConditionalExpNodeVisitor& visitor) const {
  return visitor.EvaluateMediaQuerySet(*query_set_);
}

void IfTestMedia::SerializeTo(std::u16string& builder) const {
  NOTREACHED();
}

bool IfTestMedia::ContainsUnknown() const {
  return query_set_->Queries().front()->ExpNode()->ContainsUnknown();
}

KleeneValue IfTestSupports::Evaluate(ConditionalExpNodeVisitor& visitor) const {
  return result_ ? KleeneValue::kTrue : KleeneValue::kFalse;
}

void IfTestSupports::SerializeTo(std::u16string& builder) const {
  NOTREACHED();
}

bool IfTestSupports::ContainsUnknown() const {
  return false;
}

KleeneValue IfConditionElse::Evaluate(
    ConditionalExpNodeVisitor& visitor) const {
  return KleeneValue::kTrue;
}

void IfConditionElse::SerializeTo(std::u16string& builder) const {
  NOTREACHED();
}

bool IfConditionElse::ContainsUnknown() const {
  return false;
}

}  // namespace mitto
