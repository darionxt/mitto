// Copyright 2020 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/container_query.h"

#include <utility>

#include "base/check.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

ContainerQuery::ContainerQuery(std::u16string name,
                               std::unique_ptr<ConditionalExpNode> condition)
    : name_(std::move(name)), condition_(std::move(condition)) {
  CHECK(condition_ || !name_.empty());
}

ContainerQuery::~ContainerQuery() = default;

std::u16string ContainerQuery::CssText() const {
  std::u16string text;
  if (!name_.empty()) {
    SerializeIdentifier(name_, text);
    if (condition_) {
      text += u' ';
    }
  }
  if (condition_) {
    condition_->SerializeTo(text);
  }
  return text;
}

ContainerQuerySet::ContainerQuerySet(
    std::vector<std::unique_ptr<ContainerQuery>> queries)
    : queries_(std::move(queries)) {
  CHECK(!queries_.empty());
}

ContainerQuerySet::~ContainerQuerySet() = default;

std::u16string ContainerQuerySet::CssText() const {
  std::u16string text;
  for (const std::unique_ptr<ContainerQuery>& query : queries_) {
    if (!text.empty()) {
      text += u", ";
    }
    text += query->CssText();
  }
  return text;
}

}  // namespace mitto
