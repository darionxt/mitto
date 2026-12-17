// Copyright 2020 The Chromium Authors
// Copyright 2022 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/style_box_types.h"

#include <utility>

namespace mitto {

StyleAspectRatio::StyleAspectRatio(EAspectRatioType type,
                                   const gfx::SizeF& ratio)
    : type_(type), ratio_(ratio), layout_ratio_(LayoutRatioFromSizeF(ratio)) {}

StyleIntrinsicLength::StyleIntrinsicLength() = default;

StyleIntrinsicLength::StyleIntrinsicLength(bool has_auto,
                                           std::optional<Length> length)
    : has_auto_(has_auto), length_(std::move(length)) {}

StyleIntrinsicLength::StyleIntrinsicLength(const StyleIntrinsicLength& other) =
    default;

StyleIntrinsicLength::StyleIntrinsicLength(StyleIntrinsicLength&& other) =
    default;

StyleIntrinsicLength& StyleIntrinsicLength::operator=(
    const StyleIntrinsicLength& other) = default;

StyleIntrinsicLength& StyleIntrinsicLength::operator=(
    StyleIntrinsicLength&& other) = default;

StyleIntrinsicLength::~StyleIntrinsicLength() = default;

}  // namespace mitto
