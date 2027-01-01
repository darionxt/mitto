// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/offset_mapping_builder.h"

#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"

namespace mitto {

namespace {

// Returns 0 unless |layout_object| is the remaining text of a node styled with
// ::first-letter, in which case it returns the start offset of the remaining
// text. When ::first-letter is applied to generated content, e.g. ::before,
// remaining part contains text for remaining part only instead of all text.
uint32_t GetAssociatedStartOffset(const LayoutObject* layout_object) {
  const auto* const text_fragment =
      DynamicTo<LayoutTextFragment>(layout_object);
  if (!text_fragment || !text_fragment->AssociatedTextNode()) {
    return 0;
  }
  return text_fragment->Start();
}

}  // namespace

OffsetMappingBuilder::SourceScope::SourceScope(
    OffsetMappingBuilder& builder,
    const LayoutObject* layout_object)
    : builder_(builder),
      previous_layout_object_(
          std::exchange(builder.current_layout_object_, layout_object)),
      offset_(&builder.current_offset_,
              GetAssociatedStartOffset(layout_object)) {
  builder_.has_open_unit_ = false;
}

OffsetMappingBuilder::SourceScope::~SourceScope() {
  builder_.has_open_unit_ = false;
  builder_.current_layout_object_ = previous_layout_object_;
}

OffsetMappingBuilder::OffsetMappingBuilder() = default;

OffsetMappingBuilder::~OffsetMappingBuilder() = default;

void OffsetMappingBuilder::Append(OffsetMappingUnitType type,
                                  uint32_t dom_length,
                                  uint32_t text_content_length) {
  DCHECK_GT(dom_length, 0u);
  const uint32_t dom_start = current_offset_;
  const uint32_t text_content_start = destination_length_;
  current_offset_ += dom_length;
  destination_length_ += text_content_length;
  if (!current_layout_object_) {
    return;
  }
  const OffsetMappingUnit unit(type, *current_layout_object_, dom_start,
                               current_offset_, text_content_start,
                               destination_length_);
  // Each changed character has a unit of its own.
  if (has_open_unit_ && type != OffsetMappingUnitType::kVariable &&
      mapping_units_.back().Concatenate(unit)) {
    return;
  }
  mapping_units_.push_back(unit);
  has_open_unit_ = true;
}

void OffsetMappingBuilder::AppendIdentityMapping(uint32_t length) {
  Append(OffsetMappingUnitType::kIdentity, length, length);
}

void OffsetMappingBuilder::RevertIdentityMapping1() {
  CHECK(!current_layout_object_);
  --destination_length_;
}

void OffsetMappingBuilder::AppendCollapsedMapping(uint32_t length) {
  Append(OffsetMappingUnitType::kCollapsed, length, 0);
}

void OffsetMappingBuilder::AppendVariableMapping(uint32_t dom_length,
                                                 uint32_t text_content_length) {
  DCHECK_GT(text_content_length, 0u);
  Append(OffsetMappingUnitType::kVariable, dom_length, text_content_length);
}

void OffsetMappingBuilder::CollapseTrailingSpace(uint32_t space_offset) {
  DCHECK_LT(space_offset, destination_length_);
  --destination_length_;

  size_t position = mapping_units_.size();
  while (position &&
         mapping_units_[position - 1].text_content_start_ > space_offset) {
    OffsetMappingUnit& unit = mapping_units_[--position];
    --unit.text_content_start_;
    --unit.text_content_end_;
  }
  if (!position ||
      mapping_units_[position - 1].text_content_end_ <= space_offset) {
    return;
  }
  --position;

  // Split the unit that has the space to what is before it, the space and what
  // is after it, and join each to what it continues.
  const OffsetMappingUnit unit = mapping_units_[position];
  DCHECK(unit.GetType() == OffsetMappingUnitType::kIdentity);
  const uint32_t space_dom_offset =
      unit.dom_start_ + space_offset - unit.text_content_start_;
  mapping_units_.EraseAt(position);
  const auto insert = [&](const OffsetMappingUnit& part) {
    if (!position || !mapping_units_[position - 1].Concatenate(part)) {
      mapping_units_.insert(position++, part);
    }
  };
  if (space_dom_offset > unit.dom_start_) {
    insert(OffsetMappingUnit(OffsetMappingUnitType::kIdentity,
                             unit.GetLayoutObject(), unit.dom_start_,
                             space_dom_offset, unit.text_content_start_,
                             space_offset));
  }
  insert(OffsetMappingUnit(OffsetMappingUnitType::kCollapsed,
                           unit.GetLayoutObject(), space_dom_offset,
                           space_dom_offset + 1, space_offset, space_offset));
  if (space_dom_offset + 1 < unit.dom_end_) {
    insert(OffsetMappingUnit(OffsetMappingUnitType::kIdentity,
                             unit.GetLayoutObject(), space_dom_offset + 1,
                             unit.dom_end_, space_offset,
                             unit.text_content_end_ - 1));
  }
  while (position < mapping_units_.size() &&
         mapping_units_[position - 1].Concatenate(mapping_units_[position])) {
    mapping_units_.EraseAt(position);
  }
}

void OffsetMappingBuilder::RestoreTrailingCollapsibleSpace(
    const LayoutText& layout_text,
    uint32_t offset) {
  ++destination_length_;
  for (size_t i = mapping_units_.size(); i; --i) {
    OffsetMappingUnit& unit = mapping_units_[i - 1];
    // There is always a unit of the space.
    CHECK_GE(unit.text_content_end_, offset);
    if (unit.text_content_start_ != offset ||
        unit.text_content_end_ != offset ||
        &unit.GetLayoutObject() != &layout_text) {
      ++unit.text_content_start_;
      ++unit.text_content_end_;
      continue;
    }
    DCHECK(unit.IsCollapsed());
    const uint32_t original_dom_end = unit.dom_end_;
    unit.type_ = OffsetMappingUnitType::kIdentity;
    unit.dom_end_ = unit.dom_start_ + 1;
    unit.text_content_end_ = unit.text_content_start_ + 1;
    if (original_dom_end > unit.dom_end_) {
      // When we collapsed multiple spaces, e.g. <b>   </b>.
      const OffsetMappingUnit rest(
          OffsetMappingUnitType::kCollapsed, layout_text, unit.dom_end_,
          original_dom_end, unit.text_content_end_, unit.text_content_end_);
      mapping_units_.insert(i, rest);
    }
    return;
  }
  NOTREACHED();
}

const OffsetMapping* OffsetMappingBuilder::Build() {
  return bindings::MakeGarbageCollected<OffsetMapping>(
      std::move(mapping_units_));
}

}  // namespace mitto
