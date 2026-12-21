// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/property_registry.cc

#include "mitto/css/property_registry.h"

#include <utility>

#include "base/check.h"

namespace mitto {

PropertyRegistry::PropertyRegistry() = default;

PropertyRegistry::~PropertyRegistry() = default;

void PropertyRegistry::RegisterProperty(
    std::u16string_view name,
    scoped_refptr<const PropertyRegistration> registration) {
  DCHECK(!IsInRegisteredPropertySet(name));
  registered_properties_.insert_or_assign(std::u16string(name),
                                          std::move(registration));
  ++version_;
}

void PropertyRegistry::DeclareProperty(
    std::u16string_view name,
    scoped_refptr<const PropertyRegistration> registration) {
  declared_properties_.insert_or_assign(std::u16string(name),
                                        std::move(registration));
  ++version_;
}

void PropertyRegistry::RemoveDeclaredProperties() {
  if (declared_properties_.empty()) {
    return;
  }
  declared_properties_.clear();
  ++version_;
}

const PropertyRegistration* PropertyRegistry::Registration(
    std::u16string_view name) const {
  for (const RegistrationMap* const map :
       {&registered_properties_, &declared_properties_}) {
    if (const auto it = map->find(name); it != map->end()) {
      return it->second.get();
    }
  }
  return nullptr;
}

PropertyRegistry::RegistrationMap PropertyRegistry::ActiveRegistrations()
    const {
  RegistrationMap active = registered_properties_;
  // Adds only the names that are not there.
  active.insert(declared_properties_.begin(), declared_properties_.end());
  return active;
}

bool PropertyRegistry::IsEmpty() const {
  return registered_properties_.empty() && declared_properties_.empty();
}

bool PropertyRegistry::IsInRegisteredPropertySet(
    std::u16string_view name) const {
  return registered_properties_.contains(name);
}

}  // namespace mitto
