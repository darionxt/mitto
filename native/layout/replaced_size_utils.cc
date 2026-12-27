// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/replaced_size_utils.h"

#include <algorithm>
#include <optional>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/dom/document.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/scrollbars.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"

namespace mitto {

namespace {

LogicalSize ComputeDefaultNaturalSize(const BlockNode& node) {
  const auto& style = node.Style();
  PhysicalSize natural_size{LayoutUnit(LayoutReplaced::kDefaultWidth),
                            LayoutUnit(LayoutReplaced::kDefaultHeight)};
  natural_size.Scale(style.EffectiveZoom());
  return ToLogicalSize(natural_size, style.GetWritingMode());
}

// This takes the aspect-ratio, and natural-sizes and normalizes them returning
// the border-box natural-size.
//
// The following combinations are possible:
//  - an aspect-ratio with a natural-size
//  - an aspect-ratio with no natural-size
//  - no aspect-ratio with a natural-size
//
// It is not possible to have no aspect-ratio with no natural-size (as we'll
// use the default replaced size of 300x150 as a last resort).
// https://www.w3.org/TR/CSS22/visudet.html#inline-replaced-width
std::optional<LogicalSize> ComputeNormalizedNaturalSize(
    const BlockNode& node,
    const BoxStrut& border_padding,
    const EBoxSizing box_sizing,
    const LogicalSize& aspect_ratio) {
  std::optional<LayoutUnit> intrinsic_inline;
  std::optional<LayoutUnit> intrinsic_block;
  node.IntrinsicSize(&intrinsic_inline, &intrinsic_block);

  // Add the border-padding. If we *don't* have an aspect-ratio use the default
  // natural size (300x150).
  if (intrinsic_inline) {
    intrinsic_inline = *intrinsic_inline + border_padding.InlineSum();
  } else if (aspect_ratio.IsEmpty()) {
    intrinsic_inline = ComputeDefaultNaturalSize(node).inline_size +
                       border_padding.InlineSum();
  }

  if (intrinsic_block) {
    intrinsic_block = *intrinsic_block + border_padding.BlockSum();
  } else if (aspect_ratio.IsEmpty()) {
    intrinsic_block =
        ComputeDefaultNaturalSize(node).block_size + border_padding.BlockSum();
  }

  // If we have one natural size reflect via. the aspect-ratio.
  if (!intrinsic_inline && intrinsic_block) {
    DCHECK(!aspect_ratio.IsEmpty());
    intrinsic_inline = InlineSizeFromAspectRatio(border_padding, aspect_ratio,
                                                 box_sizing, *intrinsic_block);
  }
  // There are cases where the natural-size wont match the aspect-ratio. Always
  // coerce the natural block-size to respect the aspect-ratio when present.
  if (intrinsic_inline && (!intrinsic_block || !aspect_ratio.IsEmpty())) {
    DCHECK(!aspect_ratio.IsEmpty());
    intrinsic_block = BlockSizeFromAspectRatio(border_padding, aspect_ratio,
                                               box_sizing, *intrinsic_inline);
  }

  DCHECK(intrinsic_inline.has_value() == intrinsic_block.has_value());
  if (intrinsic_inline && intrinsic_block) {
    return LogicalSize(*intrinsic_inline, *intrinsic_block);
  }

  return std::nullopt;
}

// LayoutView::ViewLogicalHeightForPercentages().
LayoutUnit ViewLogicalHeightForPercentages(const LayoutView& view) {
  const PhysicalSize size = view.InitialContainingBlockSize();
  const Scrollbars* const scrollbars = view.GetScrollbars();
  if (view.IsHorizontalWritingMode()) {
    return size.height -
           LayoutUnit(scrollbars ? scrollbars->HorizontalHeight(view) : 0);
  }
  return size.width -
         LayoutUnit(scrollbars ? scrollbars->VerticalWidth(view) : 0);
}

// The main part of ComputeReplacedSize(). This function doesn't handle a
// case of <svg> as the documentElement.
LogicalSize ComputeReplacedSizeInternal(const BlockNode& node,
                                        const ConstraintSpace& space,
                                        const BoxStrut& border_padding,
                                        ReplacedSizeMode mode) {
  DCHECK(node.IsReplaced());

  const ComputedStyle& style = node.Style();
  const EBoxSizing box_sizing = style.BoxSizingForAspectRatio();
  const LogicalSize aspect_ratio = node.GetReplacedAspectRatio();
  const std::optional<LogicalSize> natural_size = ComputeNormalizedNaturalSize(
      node, border_padding, box_sizing, aspect_ratio);

  const Length& block_length = style.LogicalHeight();

  auto BlockSizeFunc = [&](SizeType) -> LayoutUnit {
    if (aspect_ratio.IsEmpty()) {
      DCHECK(natural_size);
      return natural_size->block_size;
    }
    if (mode == ReplacedSizeMode::kNormal) {
      return ComputeReplacedSizeInternal(node, space, border_padding,
                                         ReplacedSizeMode::kIgnoreBlockLengths)
          .block_size;
    }
    if (natural_size) {
      return natural_size->block_size;
    }
    return kIndefiniteSize;
  };

  MinMaxSizes block_min_max_sizes;
  std::optional<LayoutUnit> replaced_block;
  if (mode == ReplacedSizeMode::kIgnoreBlockLengths) {
    // Don't resolve any block lengths or constraints.
    block_min_max_sizes = {LayoutUnit(), LayoutUnit::Max()};
  } else {
    // Replaced elements in quirks-mode resolve their min/max block-sizes
    // against a different size than the main size. See:
    //  - https://www.w3.org/TR/CSS21/visudet.html#min-max-heights
    //  - https://bugs.chromium.org/p/chromium/issues/detail?id=385877
    // For the history on this behavior. Fortunately if this is the case we can
    // just use the given available size to resolve these sizes against.
    const LayoutUnit min_max_percentage_resolution_size =
        node.GetDocument().InQuirksMode() && !node.IsOutOfFlowPositioned()
            ? space.AvailableSize().block_size
            : space.PercentageResolutionBlockSize();

    block_min_max_sizes = {
        ResolveMinBlockLength(space, style, border_padding, BlockSizeFunc,
                              style.LogicalMinHeight(),
                              /* auto_length */ nullptr,
                              /* override_available_size */ kIndefiniteSize,
                              &min_max_percentage_resolution_size),
        ResolveMaxBlockLength(space, style, border_padding,
                              style.LogicalMaxHeight(), BlockSizeFunc,
                              /* override_available_size */ kIndefiniteSize,
                              &min_max_percentage_resolution_size)};
    block_min_max_sizes.max_size =
        std::max(block_min_max_sizes.min_size, block_min_max_sizes.max_size);

    if (space.IsFixedBlockSize()) {
      replaced_block = space.AvailableSize().block_size;
      DCHECK_GE(*replaced_block, 0);
    } else {
      const Length& auto_block_length = space.IsBlockAutoBehaviorStretch()
                                            ? Length::Stretch()
                                            : Length::FitContent();
      const LayoutUnit block_size =
          ResolveMainBlockLength(space, style, border_padding, block_length,
                                 &auto_block_length, BlockSizeFunc);
      if (block_size != kIndefiniteSize) {
        DCHECK_GE(block_size, LayoutUnit());
        replaced_block = block_min_max_sizes.ClampSizeToMinAndMax(block_size);
      }
    }
  }

  // We can only compute the transferred min/max sizes if we have an
  // aspect-ratio.
  const MinMaxSizes transferred_min_max_sizes =
      aspect_ratio.IsEmpty()
          ? MinMaxSizes{LayoutUnit(), LayoutUnit::Max()}
          : ComputeTransferredMinMaxInlineSizes(
                aspect_ratio, block_min_max_sizes, border_padding, box_sizing);

  const Length& inline_length = style.LogicalWidth();

  auto MinMaxSizesFunc = [&](SizeType) -> MinMaxSizesResult {
    LayoutUnit size;
    if (aspect_ratio.IsEmpty()) {
      DCHECK(natural_size);
      size = natural_size->inline_size;
    } else if (replaced_block) {
      size = InlineSizeFromAspectRatio(border_padding, aspect_ratio, box_sizing,
                                       *replaced_block);
    } else if (natural_size) {
      DCHECK_NE(mode, ReplacedSizeMode::kIgnoreInlineLengths);
      size = mode == ReplacedSizeMode::kNormal
                 ? ComputeReplacedSizeInternal(
                       node, space, border_padding,
                       ReplacedSizeMode::kIgnoreInlineLengths)
                       .inline_size
                 : natural_size->inline_size;
    } else {
      // We don't have a natural size.
      size = kIndefiniteSize;
    }

    // |depends_on_block_constraints| doesn't matter in this context.
    MinMaxSizes sizes;
    sizes.min_size = sizes.max_size = size;
    return {sizes, /* depends_on_block_constraints */ false};
  };

  MinMaxSizes inline_min_max_sizes;
  std::optional<LayoutUnit> replaced_inline;
  if (mode == ReplacedSizeMode::kIgnoreInlineLengths) {
    // Just use the transferred sizes.
    inline_min_max_sizes = transferred_min_max_sizes;
  } else {
    inline_min_max_sizes = {
        ResolveMinInlineLength(space, style, border_padding, MinMaxSizesFunc,
                               style.LogicalMinWidth()),
        ResolveMaxInlineLength(space, style, border_padding, MinMaxSizesFunc,
                               style.LogicalMaxWidth())};

    // Ensure the max-size encompasses the min-size.
    inline_min_max_sizes.max_size =
        std::max(inline_min_max_sizes.min_size, inline_min_max_sizes.max_size);

    if (space.IsFixedInlineSize()) {
      replaced_inline = space.AvailableSize().inline_size;
      DCHECK_GE(*replaced_inline, 0);
    } else {
      const Length& auto_length = space.IsInlineAutoBehaviorStretch()
                                      ? Length::Stretch()
                                      : Length::FitContent();
      const LayoutUnit inline_size =
          ResolveMainInlineLength(space, style, border_padding, MinMaxSizesFunc,
                                  inline_length, &auto_length);
      if (inline_size != kIndefiniteSize) {
        DCHECK_GE(inline_size, LayoutUnit());
        replaced_inline =
            inline_min_max_sizes.ClampSizeToMinAndMax(inline_size);
      }
    }

    // Transfer the block min/max sizes if we didn't resolve our main size.
    if (!replaced_inline) {
      // https://drafts.csswg.org/css-sizing-4/#aspect-ratio-size-transfers
      inline_min_max_sizes.min_size =
          std::max(inline_min_max_sizes.min_size,
                   std::min(transferred_min_max_sizes.min_size,
                            inline_min_max_sizes.max_size));
      inline_min_max_sizes.max_size = std::min(
          inline_min_max_sizes.max_size, transferred_min_max_sizes.max_size);
    }
  }

  if (replaced_inline && replaced_block) {
    return LogicalSize(*replaced_inline, *replaced_block);
  }

  auto StretchFit = [&]() -> LayoutUnit {
    // Stretch to the available-size if it is definite.
    if (space.AvailableSize().inline_size != kIndefiniteSize) {
      return ResolveMainInlineLength(
          space, style, border_padding,
          [](SizeType) -> MinMaxSizesResult { NOTREACHED(); },
          Length::Stretch(), /* auto_length */ nullptr,
          /* override_available_size */ kIndefiniteSize);
    }

    // All browsers now use the default natural-size for a percentage.
    if (inline_length.HasPercent()) {
      return ComputeDefaultNaturalSize(node).inline_size +
             border_padding.InlineSum();
    }

    return border_padding.InlineSum();
  };

  // We have *only* an aspect-ratio with no sizes (natural or otherwise), we
  // default to stretching.
  if (!natural_size && !replaced_inline && !replaced_block) {
    replaced_inline = inline_min_max_sizes.ClampSizeToMinAndMax(StretchFit());
  }

  // We only know one size, the other gets computed via the aspect-ratio (if
  // present), or defaults to the natural-size.
  if (replaced_inline) {
    DCHECK(!replaced_block);
    DCHECK(natural_size || !aspect_ratio.IsEmpty());
    replaced_block = aspect_ratio.IsEmpty() ? natural_size->block_size
                                            : BlockSizeFromAspectRatio(
                                                  border_padding, aspect_ratio,
                                                  box_sizing, *replaced_inline);
    replaced_block = block_min_max_sizes.ClampSizeToMinAndMax(*replaced_block);
    return LogicalSize(*replaced_inline, *replaced_block);
  }

  if (replaced_block) {
    DCHECK(!replaced_inline);
    DCHECK(natural_size || !aspect_ratio.IsEmpty());
    replaced_inline = aspect_ratio.IsEmpty() ? natural_size->inline_size
                                             : InlineSizeFromAspectRatio(
                                                   border_padding, aspect_ratio,
                                                   box_sizing, *replaced_block);
    replaced_inline =
        inline_min_max_sizes.ClampSizeToMinAndMax(*replaced_inline);
    return LogicalSize(*replaced_inline, *replaced_block);
  }

  // Both sizes are unknown - use the natural-size.
  return {inline_min_max_sizes.ClampSizeToMinAndMax(natural_size->inline_size),
          block_min_max_sizes.ClampSizeToMinAndMax(natural_size->block_size)};
}

}  // namespace

LogicalSize ComputeReplacedSize(const BlockNode& node,
                                const ConstraintSpace& space,
                                const BoxStrut& border_padding,
                                ReplacedSizeMode mode) {
  const LayoutBox& box = *node.GetLayoutBox();
  if (const auto* const svg_root = DynamicTo<LayoutSVGRoot>(box);
      svg_root && svg_root->IsEmbeddedThroughFrameContainingSVGDocument()) {
    LogicalSize size = space.AvailableSize();
    size.block_size = node.Style().IsHorizontalWritingMode()
                          ? node.InitialContainingBlockSize().height
                          : node.InitialContainingBlockSize().width;
    return size;
  }

  LogicalSize size =
      ComputeReplacedSizeInternal(node, space, border_padding, mode);

  // Blink also gives an svg that is the document of an image the size of that,
  // of which a Page has none.
  const Length& logical_height = node.Style().LogicalHeight();
  if (box.IsSVGRoot() && box.IsDocumentElement() &&
      logical_height.HasPercent()) {
    size.block_size = ValueForLength(
        logical_height, ViewLogicalHeightForPercentages(*box.View()));
  }
  return size;
}

}  // namespace mitto
