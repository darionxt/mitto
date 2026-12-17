// Copyright 2020 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The queries of an @container rule:
// https://drafts.csswg.org/css-conditional-5/#container-rule
//
// Blink's query also keeps which containers it may select, which nothing here
// asks for yet.
//
// Upstream: third_party/blink/renderer/core/css/container_query.h
// Upstream: third_party/blink/renderer/core/css/container_query.cc
// Upstream: third_party/blink/renderer/core/css/container_query_set.h
// Upstream: third_party/blink/renderer/core/css/container_query_set.cc

#ifndef MITTO_CSS_CONTAINER_QUERY_H_
#define MITTO_CSS_CONTAINER_QUERY_H_

#include <memory>
#include <string>
#include <vector>

#include "base/memory/ref_counted.h"
#include "mitto/css/media_query.h"

namespace mitto {

// Holds a name, a condition or both.
class ContainerQuery {
 public:
  ContainerQuery(std::u16string name,
                 std::unique_ptr<ConditionalExpNode> condition);
  ContainerQuery(const ContainerQuery&) = delete;
  ContainerQuery& operator=(const ContainerQuery&) = delete;
  ~ContainerQuery();

  // The container's name, or empty for a container of any name.
  const std::u16string& Name() const { return name_; }
  // Null for a query that only names its container.
  const ConditionalExpNode* Condition() const { return condition_.get(); }

  std::u16string CssText() const;

 private:
  const std::u16string name_;
  const std::unique_ptr<ConditionalExpNode> condition_;
};

// One or more queries, of which one has to match. Counted references, since a
// rule that the CSSOM changes shares them with the rule before.
class ContainerQuerySet final : public base::RefCounted<ContainerQuerySet> {
 public:
  explicit ContainerQuerySet(
      std::vector<std::unique_ptr<ContainerQuery>> queries);
  ContainerQuerySet(const ContainerQuerySet&) = delete;
  ContainerQuerySet& operator=(const ContainerQuerySet&) = delete;

  const std::vector<std::unique_ptr<ContainerQuery>>& Queries() const {
    return queries_;
  }

  std::u16string CssText() const;

 private:
  friend class base::RefCounted<ContainerQuerySet>;

  ~ContainerQuerySet();

  const std::vector<std::unique_ptr<ContainerQuery>> queries_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CONTAINER_QUERY_H_
