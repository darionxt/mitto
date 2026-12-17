// Copyright 2019 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_property.h"

#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_name_lookup.h"

namespace mitto {

namespace {

// `id`, or the property that takes its place while that one is exposed, or
// kInvalid if neither is there in `mode`.
CssPropertyId ExposedProperty(CssPropertyId id,
                              const bindings::RuntimeFeatureSet& features,
                              CssParserMode mode) {
  const CssProperty& property = CssProperty::Get(id);
  if (property.alternative != CssPropertyId::kInvalid) {
    const CssPropertyId exposed =
        ExposedProperty(property.alternative, features, mode);
    if (exposed != CssPropertyId::kInvalid) {
      return exposed;
    }
  }
  return property.IsExposedInMode(features, mode) ? id
                                                  : CssPropertyId::kInvalid;
}

}  // namespace

// static
const CssProperty& CssProperty::Get(CssPropertyId id) {
  CHECK_NE(id, CssPropertyId::kInvalid);
  return CssPropertyTable()[static_cast<size_t>(id)];
}

CssExposure CssProperty::Exposure(
    const bindings::RuntimeFeatureSet& features) const {
  // While the property that takes this one's place is there, this one is not.
  for (CssPropertyId next = alternative; next != CssPropertyId::kInvalid;) {
    const CssProperty& other = Get(next);
    if (other.feature && features.IsEnabled(*other.feature)) {
      return CssExposure::kNone;
    }
    next = other.alternative;
  }
  if (feature && !features.IsEnabled(*feature)) {
    return CssExposure::kNone;
  }
  return Has(kInternal) ? CssExposure::kUaSheet : CssExposure::kWeb;
}

bool CssProperty::IsExposedInMode(const bindings::RuntimeFeatureSet& features,
                                  CssParserMode mode) const {
  const CssExposure exposure = Exposure(features);
  return IsUaSheetBehavior(mode) ? exposure != CssExposure::kNone
                                 : exposure == CssExposure::kWeb;
}

bool CssProperty::IsAffectedByAll(
    const bindings::RuntimeFeatureSet& features) const {
  return Has(kAffectedByAll | kProperty) && IsWebExposed(features);
}

CssPropertyId ResolveCssPropertyId(CssPropertyId id) {
  return IsCssPropertyAlias(id) ? CssProperty::Get(id).aliased : id;
}

CssPropertyId UnresolvedCssPropertyId(
    std::u16string_view name,
    const bindings::RuntimeFeatureSet& features,
    CssParserMode mode) {
  if (name.size() >= 3 && name.starts_with(u"--")) {
    return CssPropertyId::kVariable;
  }
  const CssPropertyNameEntry* const entry =
      FindCssName(CssPropertyNames(), name, kMaxCssPropertyNameLength);
  return entry ? ExposedProperty(entry->id, features, mode)
               : CssPropertyId::kInvalid;
}

CssPropertyId CssPropertyIdFromName(
    std::u16string_view name,
    const bindings::RuntimeFeatureSet& features) {
  return ResolveCssPropertyId(UnresolvedCssPropertyId(name, features));
}

CssPropertyId CssDescriptorIdFromName(std::u16string_view name) {
  if (name.size() >= 3 && name.starts_with(u"--")) {
    return CssPropertyId::kVariable;
  }
  // No descriptor's name is longer than the longest property's.
  const CssPropertyNameEntry* const entry =
      FindCssName(CssDescriptorNames(), name, kMaxCssPropertyNameLength);
  return entry ? entry->id : CssPropertyId::kInvalid;
}

CssPropertyName::CssPropertyName(CssPropertyId id) : id_(id) {
  DCHECK_NE(id, CssPropertyId::kInvalid);
  DCHECK_NE(id, CssPropertyId::kVariable);
}

CssPropertyName::CssPropertyName(std::u16string custom_property_name)
    : id_(CssPropertyId::kVariable),
      custom_property_name_(std::move(custom_property_name)) {}

CssPropertyName::CssPropertyName(const CssPropertyName&) = default;
CssPropertyName::CssPropertyName(CssPropertyName&&) = default;
CssPropertyName& CssPropertyName::operator=(const CssPropertyName&) = default;
CssPropertyName& CssPropertyName::operator=(CssPropertyName&&) = default;
CssPropertyName::~CssPropertyName() = default;

// static
std::optional<CssPropertyName> CssPropertyName::From(
    std::u16string_view name,
    const bindings::RuntimeFeatureSet& features) {
  const CssPropertyId id = CssPropertyIdFromName(name, features);
  if (id == CssPropertyId::kInvalid) {
    return std::nullopt;
  }
  if (id == CssPropertyId::kVariable) {
    return CssPropertyName(std::u16string(name));
  }
  return CssPropertyName(id);
}

std::u16string CssPropertyName::ToString() const {
  if (IsCustomProperty()) {
    return custom_property_name_;
  }
  return base::ASCIIToUTF16(CssProperty::Get(id_).name);
}

}  // namespace mitto
