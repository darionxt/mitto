// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012, 2013 Apple Inc.
// All rights reserved.
// Copyright (C) 2011 Research In Motion Limited. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2008, 2012 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.

#include "mitto/css/css_property_value_set.h"

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/css/style_property_serializer.h"
#include "mitto/css/style_property_shorthand.h"

namespace mitto {

namespace {

bool HasAll(base::span<const CssPropertyValue> properties) {
  return std::ranges::any_of(properties, [](const CssPropertyValue& property) {
    return property.PropertyId() == CssPropertyId::kAll;
  });
}

// Whether both are in one group of logical and physical properties, such as
// margin, and one maps to sides by the writing mode and the other does not.
bool IsInSameLogicalGroupWithDifferentMappingLogic(const CssProperty& property,
                                                   CssPropertyId other_id) {
  if (other_id == CssPropertyId::kVariable) {
    return false;
  }
  const CssProperty& other = CssProperty::Get(other_id);
  return property.logical_group != CssLogicalGroup::kNone &&
         property.logical_group == other.logical_group &&
         property.IsLogical() != other.IsLogical();
}

bool IsAffectedByAll(const CssPropertyName& name,
                     const bindings::RuntimeFeatureSet& features) {
  return !name.IsCustomProperty() &&
         CssProperty::Get(name.id()).IsAffectedByAll(features);
}

// A Page runs one thread, so one number serves every document.
uint64_t NextId() {
  static uint64_t last_id = 0;
  return ++last_id;
}

}  // namespace

CssPropertyValueSet::CssPropertyValueSet(
    std::vector<CssPropertyValue> properties,
    CssParserMode mode)
    : properties_(std::move(properties)),
      has_all_(HasAll(properties_)),
      id_(NextId()),
      mode_(mode) {}

CssPropertyValueSet::~CssPropertyValueSet() = default;

bool CssPropertyValueSet::operator==(const CssPropertyValueSet& other) const {
  return this == &other || properties_ == other.properties_;
}

std::optional<size_t> CssPropertyValueSet::FindPropertyIndex(
    CssPropertyId id) const {
  DCHECK_NE(id, CssPropertyId::kVariable);
  const auto found =
      std::ranges::find(properties_, id, &CssPropertyValue::PropertyId);
  if (found == properties_.end()) {
    return std::nullopt;
  }
  return static_cast<size_t>(found - properties_.begin());
}

std::optional<size_t> CssPropertyValueSet::FindPropertyIndex(
    std::u16string_view custom_property_name) const {
  return FindPropertyIndex(
      CssPropertyName(std::u16string(custom_property_name)));
}

std::optional<size_t> CssPropertyValueSet::FindPropertyIndex(
    const CssPropertyName& name) const {
  const auto found =
      std::ranges::find(properties_, name, &CssPropertyValue::name);
  if (found == properties_.end()) {
    return std::nullopt;
  }
  return static_cast<size_t>(found - properties_.begin());
}

const CssValue* CssPropertyValueSet::GetPropertyCssValue(
    const CssPropertyName& name) const {
  const std::optional<size_t> index = FindPropertyIndex(name);
  return index ? &properties_[*index].Value() : nullptr;
}

std::u16string CssPropertyValueSet::GetPropertyValue(
    const CssPropertyName& name,
    const bindings::RuntimeFeatureSet& features) const {
  const std::optional<size_t> all =
      has_all_ ? FindPropertyIndex(CssPropertyId::kAll) : std::nullopt;
  if (name.id() == CssPropertyId::kAll) {
    // Only where nothing after it that it sets has another value.
    if (!all || std::ranges::any_of(
                    Properties().subspan(*all + 1),
                    [&](const CssPropertyValue& property) {
                      return IsAffectedByAll(property.name(), features) &&
                             !(property.Value() == properties_[*all].Value());
                    })) {
      return u"";
    }
    return properties_[*all].Value().CssText();
  }
  if (!name.IsCustomProperty() &&
      !ShorthandForProperty(name.id(), features).longhands.empty()) {
    std::optional<std::u16string> value =
        SerializeShorthand(*this, name.id(), features);
    if (value) {
      return *std::move(value);
    }
  }
  const std::optional<size_t> index = FindPropertyIndex(name);
  // Blink also gives the value of `all` for a custom property, which it does
  // not set.
  if (all && (!index || *index < *all) &&
      (name.IsCustomProperty() || IsAffectedByAll(name, features))) {
    return properties_[*all].Value().CssText();
  }
  return index ? properties_[*index].Value().CssText() : u"";
}

std::u16string CssPropertyValueSet::AsText(
    const bindings::RuntimeFeatureSet& features) const {
  return SerializeDeclarations(*this, features);
}

CssPropertyId CssPropertyValueSet::GetPropertyShorthand(
    CssPropertyId id) const {
  const std::optional<size_t> index = FindPropertyIndex(id);
  return index ? properties_[*index].ShorthandId() : CssPropertyId::kInvalid;
}

bool CssPropertyValueSet::PropertyIsImportant(
    const CssPropertyName& name,
    const bindings::RuntimeFeatureSet& features) const {
  if (const std::optional<size_t> index = FindPropertyIndex(name)) {
    return properties_[*index].IsImportant();
  }
  if (name.IsCustomProperty()) {
    return false;
  }
  const base::span<const CssPropertyId> longhands =
      ShorthandForProperty(name.id(), features).longhands;
  return !longhands.empty() &&
         std::ranges::all_of(longhands, [&](CssPropertyId longhand) {
           return PropertyIsImportant(CssPropertyName(longhand), features);
         });
}

scoped_refptr<MutableCssPropertyValueSet> CssPropertyValueSet::MutableCopy()
    const {
  return base::MakeRefCounted<MutableCssPropertyValueSet>(properties_, mode_);
}

MutableCssPropertyValueSet::MutableCssPropertyValueSet(CssParserMode mode)
    : MutableCssPropertyValueSet({}, mode) {}

MutableCssPropertyValueSet::MutableCssPropertyValueSet(
    std::vector<CssPropertyValue> properties,
    CssParserMode mode)
    : CssPropertyValueSet(std::move(properties), mode) {}

MutableCssPropertyValueSet::~MutableCssPropertyValueSet() = default;

MutableCssPropertyValueSet::SetResult
MutableCssPropertyValueSet::SetLonghandProperty(CssPropertyValue property) {
  const CssPropertyId id = property.PropertyId();
  std::optional<size_t> index;
  if (id == CssPropertyId::kVariable) {
    index = FindPropertyIndex(property.name());
  } else {
    // The font-variant of @font-face is one descriptor, whose name is also a
    // shorthand's.
    DCHECK(id == CssPropertyId::kAll ||
           mode() == CssParserMode::kCssFontFaceRuleMode ||
           !CssProperty::Get(id).IsShorthand());
    if (id == CssPropertyId::kAll) {
      RemovePropertiesAffectedByAll();
    }
    index = FindInsertionPointForId(id);
  }
  if (index) {
    if (properties_[*index] == property) {
      return SetResult::kUnchanged;
    }
    properties_[*index] = std::move(property);
    return SetResult::kModifiedExisting;
  }
  if (id == CssPropertyId::kAll) {
    has_all_ = true;
  }
  properties_.push_back(std::move(property));
  return SetResult::kChangedPropertySet;
}

MutableCssPropertyValueSet::SetResult
MutableCssPropertyValueSet::AddParsedProperties(
    base::span<const CssPropertyValue> properties) {
  SetResult changed = SetResult::kUnchanged;
  for (const CssPropertyValue& property : properties) {
    changed = std::max(changed, SetLonghandProperty(property));
  }
  return changed;
}

void MutableCssPropertyValueSet::MergeAndOverrideOnConflict(
    const CssPropertyValueSet& other) {
  DCHECK_NE(this, &other);
  for (const CssPropertyValue& property : other.Properties()) {
    SetLonghandProperty(property);
  }
}

bool MutableCssPropertyValueSet::RemoveProperty(
    const CssPropertyName& name,
    const bindings::RuntimeFeatureSet& features,
    std::u16string* return_text) {
  if (return_text) {
    return_text->clear();
  }
  if (name.id() == CssPropertyId::kAll) {
    // Blink says whether `all` itself was there, whatever else went.
    RemovePropertiesAffectedByAll();
    const std::optional<size_t> index = FindPropertyIndex(name);
    if (index) {
      properties_.erase(properties_.begin() + *index);
      has_all_ = false;
    }
    return index.has_value();
  }
  if (!name.IsCustomProperty()) {
    const StylePropertyShorthand shorthand =
        ShorthandForProperty(name.id(), features);
    if (!shorthand.longhands.empty() &&
        RemovePropertiesInSet(shorthand.longhands)) {
      return true;
    }
  }
  const std::optional<size_t> index = FindPropertyIndex(name);
  if (!index) {
    return false;
  }
  if (return_text) {
    *return_text = properties_[*index].Value().CssText();
  }
  properties_.erase(properties_.begin() + *index);
  return true;
}

bool MutableCssPropertyValueSet::RemovePropertiesInSet(
    base::span<const CssPropertyId> ids) {
  return RemoveIf([&](const CssPropertyValue& property) {
    return std::ranges::contains(ids, property.PropertyId());
  });
}

void MutableCssPropertyValueSet::Clear() {
  properties_.clear();
  has_all_ = false;
}

std::optional<size_t> MutableCssPropertyValueSet::FindInsertionPointForId(
    CssPropertyId id) {
  const std::optional<size_t> index = FindPropertyIndex(id);
  if (!index) {
    return std::nullopt;
  }
  const CssProperty& property = CssProperty::Get(id);
  if (property.logical_group == CssLogicalGroup::kNone) {
    return index;
  }
  for (size_t later = *index + 1; later < properties_.size(); ++later) {
    if (IsInSameLogicalGroupWithDifferentMappingLogic(
            property, properties_[later].PropertyId())) {
      properties_.erase(properties_.begin() + *index);
      return std::nullopt;
    }
  }
  return index;
}

bool MutableCssPropertyValueSet::RemovePropertiesAffectedByAll() {
  // This is CssProperty::IsAffectedByAll() without the features, as no property
  // is here whose feature is off.
  return RemoveIf([](const CssPropertyValue& declaration) {
    if (declaration.PropertyId() == CssPropertyId::kVariable) {
      return false;
    }
    const CssProperty& property = CssProperty::Get(declaration.PropertyId());
    return property.Has(CssProperty::kAffectedByAll | CssProperty::kProperty) &&
           !property.Has(CssProperty::kInternal);
  });
}

template <typename Predicate>
bool MutableCssPropertyValueSet::RemoveIf(Predicate remove) {
  const size_t removed = std::erase_if(properties_, remove);
  if (removed == 0) {
    return false;
  }
  has_all_ = HasAll(properties_);
  return true;
}

}  // namespace mitto
