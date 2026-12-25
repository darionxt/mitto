// Copyright 2024 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which of its position-try-fallbacks a positioned element had when it last
// fit, which it keeps as long as that fits:
// https://drafts.csswg.org/css-anchor-position-1/#last-successful-position-option
//
// Upstream: third_party/blink/renderer/core/css/out_of_flow_data.h
// Upstream: third_party/blink/renderer/core/css/out_of_flow_data.cc
// Upstream: third_party/blink/renderer/core/css/successful_position_fallback.h
// Upstream: third_party/blink/renderer/core/css/successful_position_fallback.cc

#ifndef MITTO_DOM_OUT_OF_FLOW_DATA_H_
#define MITTO_DOM_OUT_OF_FLOW_DATA_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_anchor_types.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class OutOfFlowData {
 public:
  // The @position-try rules that the fallbacks name, in their order, with null
  // for one that is not there or that is no rule.
  using TrySets = std::vector<scoped_refptr<const CssPropertyValueSet>>;

  // What anchored() in @container asks for: the fallback that the element's
  // style is of, whether or not that is the one that counts in the end.
  struct AnchoredFallback {
    PositionTryFallback fallback;
    // Of the block that contains the element's box.
    WritingDirectionMode container_writing_direction;
  };

  OutOfFlowData();
  OutOfFlowData(const OutOfFlowData&) = delete;
  OutOfFlowData& operator=(const OutOfFlowData&) = delete;
  ~OutOfFlowData();

  // For each layout: the fallback of that `index` fits, or the style without
  // any for nullopt. Returns whether it was another one so far.
  bool SetPendingFallback(scoped_refptr<const PositionTryFallbacks> fallbacks,
                          TrySets try_sets,
                          std::optional<size_t> index);
  // None of them fits.
  void ClearPendingFallback() { pending_ = {}; }

  // ApplyPendingSuccessfulPositionFallbackAndAnchorScrollShift(), at the time
  // of the resize observers: what the last layout chose counts from now on.
  // `style` is that of the element's box, and null where it has none out of the
  // flow. `try_sets` are the rules as they are now. Returns whether what was
  // chosen before counts no more, after which the box needs another layout.
  bool ApplyPendingFallback(const ComputedStyle* style,
                            const TrySets& try_sets);

  bool HasLastSuccessfulFallback() const { return !!last_.fallbacks; }
  // Whether there is one that fit for a box with that style.
  bool HasLastSuccessfulFallback(const ComputedStyle& style) const;
  // Nullopt for the style without a fallback.
  std::optional<size_t> LastSuccessfulIndex() const { return last_.index; }

  // Null for the style without a fallback, and for an element that is no
  // container for anchored().
  const AnchoredFallback* GetAnchoredFallback() const {
    return anchored_fallback_ ? &*anchored_fallback_ : nullptr;
  }
  void SetAnchoredFallback(PositionTryFallback fallback,
                           WritingDirectionMode container_writing_direction);
  // Returns whether there was one.
  bool ClearAnchoredFallback();

 private:
  struct SuccessfulFallback {
    SuccessfulFallback();
    SuccessfulFallback(const SuccessfulFallback&);
    SuccessfulFallback& operator=(const SuccessfulFallback&);
    ~SuccessfulFallback();

    bool operator==(const SuccessfulFallback& other) const;

    // Null for none.
    scoped_refptr<const PositionTryFallbacks> fallbacks;
    TrySets try_sets;
    std::optional<size_t> index;
  };

  SuccessfulFallback last_;
  SuccessfulFallback pending_;
  std::optional<AnchoredFallback> anchored_fallback_;
};

}  // namespace mitto

#endif  // MITTO_DOM_OUT_OF_FLOW_DATA_H_
