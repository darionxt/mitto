// Copyright 2023 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/anchor_evaluator.h

#include "mitto/style/anchor_evaluator.h"

namespace mitto {

namespace {

AnchorEvaluator::Mode ModeOf(CssPropertyId property) {
  using Mode = AnchorEvaluator::Mode;
  switch (property) {
    case CssPropertyId::kTop:
      return Mode::kTop;
    case CssPropertyId::kRight:
      return Mode::kRight;
    case CssPropertyId::kBottom:
      return Mode::kBottom;
    case CssPropertyId::kLeft:
      return Mode::kLeft;
    case CssPropertyId::kWidth:
    case CssPropertyId::kMinWidth:
    case CssPropertyId::kMaxWidth:
    case CssPropertyId::kMarginLeft:
    case CssPropertyId::kMarginRight:
      return Mode::kWidth;
    case CssPropertyId::kHeight:
    case CssPropertyId::kMinHeight:
    case CssPropertyId::kMaxHeight:
    case CssPropertyId::kMarginTop:
    case CssPropertyId::kMarginBottom:
      return Mode::kHeight;
    default:
      return Mode::kNone;
  }
}

}  // namespace

AnchorEvaluator::Scope::Scope(Mode mode, AnchorEvaluator* evaluator) {
  if (evaluator) {
    reset_.emplace(&evaluator->mode_, mode);
  }
}

AnchorEvaluator::Scope::Scope(CssPropertyId property,
                              AnchorEvaluator* evaluator)
    : Scope(ModeOf(property), evaluator) {}

AnchorEvaluator::Scope::~Scope() = default;

}  // namespace mitto
