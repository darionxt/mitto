// Copyright 2020 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/container_query_evaluator.h
// Upstream: third_party/blink/renderer/core/css/css_container_values.h

#ifndef MITTO_DOM_CONTAINER_QUERY_EVALUATOR_H_
#define MITTO_DOM_CONTAINER_QUERY_EVALUATOR_H_

#include <cstdint>
#include <map>
#include <optional>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/media_query.h"
#include "mitto/css/media_query_evaluator.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_to_length_conversion_data.h"

namespace mitto {

class ComputedStyle;
class ConditionalExpNode;
class ContainerQuery;
class ContainerQuerySet;
class Element;
class StyleEngine;
struct StyleContainer;
struct UserAgentPart;

// What an element that can be a container keeps from its last layout.
struct ContainerSize {
  // ContainerQueryEvaluator::Result: what a query came to.
  struct Result {
    // Keep the query.
    scoped_refptr<const ContainerQuerySet> queries;
    bool matches = false;
    // The container's style then, if the glyphs of its font count for the
    // result and nothing around the container does.
    scoped_refptr<const ComputedStyle> glyph_style;
  };

  ContainerSize();
  ContainerSize(const ContainerSize&) = delete;
  ContainerSize& operator=(const ContainerSize&) = delete;
  ~ContainerSize();

  // Whether a query or a unit in it asked for the size.
  bool IsReferenced() const {
    return is_referenced_by_unit || !results.empty();
  }
  // Before the styles in it are made again, which ask anew.
  void ClearResults();

  // In CSS pixels.
  PhysicalSize size;
  // Those along which the box kept its size from what is in it.
  PhysicalAxes contained_axes = kPhysicalAxesNone;
  // Those of the queries in it that ask for the size. Another size that gives
  // the same ones leaves the styles as they are.
  std::map<const ContainerQuery*, Result> results;
  // Whether the container's line height counts for one of the queries, which
  // then has all of them evaluated again once it changes.
  bool uses_line_height = false;
  // Whether a unit in it asked for the size, so that any other one counts.
  bool is_referenced_by_unit = false;
  // Whether the styles in it can go by a size that it has lost.
  bool is_outdated = false;
  // StyleEngine::ValidFrom() of the styles that asked for the size.
  uint64_t valid_from = 0;
};

// Answers @container for the rules of one element, or of a pseudo-element of
// it. The styles around the element must be up to date.
// https://drafts.csswg.org/css-conditional-5/#container-queries
class ContainerQueryEvaluator {
  STACK_ALLOCATED();

 public:
  // `part` is what `element` stands for, or null where it is itself.
  ContainerQueryEvaluator(Element& element,
                          const UserAgentPart* part,
                          PseudoId pseudo_id,
                          StyleEngine& engine);
  ContainerQueryEvaluator(const ContainerQueryEvaluator&) = delete;
  ContainerQueryEvaluator& operator=(const ContainerQueryEvaluator&) = delete;
  ~ContainerQueryEvaluator();

  // ComputeSizeChange(): whether a query that asked for the size of `container`
  // comes to something else now. If none does, all of them hold for the style
  // that the container has now.
  static bool UpdateResults(Element& container, StyleEngine& engine);

  // Whether the rule applies, and all that it is in.
  bool Matches(const StyleContainer& container);
  // Whether one of the queries holds.
  bool Matches(const ContainerQuerySet& queries);

  // FindSizeForContainerAxis(): what a container unit goes by, in CSS pixels,
  // or nullopt where no container has a size along `axis`, which is one.
  std::optional<double> FindSize(PhysicalAxes axis);

 private:
  // An element that can be the container, or the part of its shadow tree of
  // the user agent's that its child is in, for which Blink's flat tree has an
  // element of its own.
  struct Candidate {
    STACK_ALLOCATED();

   public:
    Element* element;
    PseudoId part;
  };

  // Whether `query`, one of `queries`, holds.
  bool Matches(const ContainerQuery& query, const ContainerQuerySet& queries);
  // `flags` gets what the lengths in `condition` go by.
  bool Matches(const ConditionalExpNode& condition,
               const Candidate& container,
               CssToLengthConversionData::Flags& flags);
  // The next one up from `candidate`.
  static Candidate Next(const Candidate& candidate);
  const ComputedStyle& StyleOf(const Candidate& candidate);
  // The size of a container as queries see it.
  ContainerSizeValues SizeOf(Element& container, const ComputedStyle& style);
  // What `container` keeps for the styles that ask for its size.
  ContainerSize& SizeForStyles(Element& container);
  // The answer of a container to a feature of a query.
  KleeneValue EvaluateFeature(const MediaQueryExp& feature,
                              const Candidate& container,
                              CssToLengthConversionData::Flags& flags);

  // The nearest that can be the container, with a null element for none.
  const Candidate start_;
  // StyleRecalcContext::size_container: the same for what goes by a size.
  const Candidate size_start_;
  StyleEngine& engine_;
  std::map<const StyleContainer*, bool> cache_;
};

}  // namespace mitto

#endif  // MITTO_DOM_CONTAINER_QUERY_EVALUATOR_H_
