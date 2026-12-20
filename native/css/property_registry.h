// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The custom properties that a document has registered, by
// CSS.registerProperty() and by the @property rules of its active style
// sheets.
//
// Upstream: third_party/blink/renderer/core/css/property_registry.h
// Upstream: third_party/blink/renderer/core/css/property_registry.cc

#ifndef MITTO_CSS_PROPERTY_REGISTRY_H_
#define MITTO_CSS_PROPERTY_REGISTRY_H_

#include <stdint.h>

#include <functional>
#include <map>
#include <string>
#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/property_registration.h"

namespace mitto {

class PropertyRegistry final {
 public:
  using RegistrationMap = std::
      map<std::u16string, scoped_refptr<const PropertyRegistration>, std::less<>>;

  PropertyRegistry();
  PropertyRegistry(const PropertyRegistry&) = delete;
  PropertyRegistry& operator=(const PropertyRegistry&) = delete;
  ~PropertyRegistry();

  // Registers a property as CSS.registerProperty() does, once only.
  void RegisterProperty(std::u16string_view name,
                        scoped_refptr<const PropertyRegistration> registration);
  // Registers a property as an @property rule does, the last one of a name for
  // all before it.
  void DeclareProperty(std::u16string_view name,
                       scoped_refptr<const PropertyRegistration> registration);
  // Takes back what @property rules registered, and nothing else.
  void RemoveDeclaredProperties();

  // The registration that counts, CSS.registerProperty()'s over @property's, or
  // null:
  // https://drafts.css-houdini.org/css-properties-values-api-1/#determining-registration
  const PropertyRegistration* Registration(std::u16string_view name) const;
  // Each registration that counts, by its name, as Blink's iterator gives them.
  RegistrationMap ActiveRegistrations() const;
  bool IsEmpty() const;
  // Whether CSS.registerProperty() registered it:
  // https://drafts.css-houdini.org/css-properties-values-api-1/#dom-window-registeredpropertyset-slot
  bool IsInRegisteredPropertySet(std::u16string_view name) const;

  // Goes up with each change, so that what depends on the registrations can
  // tell.
  uint64_t Version() const { return version_; }

 private:
  RegistrationMap registered_properties_;
  RegistrationMap declared_properties_;
  uint64_t version_ = 0;
};

}  // namespace mitto

#endif  // MITTO_CSS_PROPERTY_REGISTRY_H_
