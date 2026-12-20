// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of the registry, but for those of a document's, and the
// registration that an @property rule gives.
//
// Upstream: third_party/blink/renderer/core/css/property_registry_test.cc

#include "mitto/css/property_registry.h"

#include <memory>
#include <string>
#include <string_view>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_syntax_definition.h"
#include "mitto/css/property_registration.h"
#include "mitto/css/style_rule.h"
#include "mitto/css/style_sheet_rules.h"
#include "mitto/test/css/css_test_helpers.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Registration = scoped_refptr<const PropertyRegistration>;

Registration UniversalRegistration() {
  return base::MakeRefCounted<PropertyRegistration>(
      CssSyntaxDefinition::CreateUniversal(), /*inherits=*/false,
      /*initial=*/nullptr);
}

Registration Register(PropertyRegistry& registry, std::u16string_view name) {
  Registration registration = UniversalRegistration();
  registry.RegisterProperty(name, registration);
  return registration;
}

Registration Declare(PropertyRegistry& registry, std::u16string_view name) {
  Registration registration = UniversalRegistration();
  registry.DeclareProperty(name, registration);
  return registration;
}

TEST(PropertyRegistryTest, RegisterProperty) {
  PropertyRegistry registry;
  EXPECT_FALSE(registry.Registration(u"--x"));
  const Registration registered = Register(registry, u"--x");
  EXPECT_EQ(registered.get(), registry.Registration(u"--x"));
}

TEST(PropertyRegistryTest, DeclareThenRegisterProperty) {
  PropertyRegistry registry;
  const Registration declared = Declare(registry, u"--x");
  EXPECT_EQ(declared.get(), registry.Registration(u"--x"));
  const Registration registered = Register(registry, u"--x");
  EXPECT_EQ(registered.get(), registry.Registration(u"--x"));
}

TEST(PropertyRegistryTest, RegisterThenDeclareProperty) {
  PropertyRegistry registry;
  const Registration registered = Register(registry, u"--x");
  Declare(registry, u"--x");
  EXPECT_EQ(registered.get(), registry.Registration(u"--x"));
}

TEST(PropertyRegistryTest, RegisterAndDeclarePropertyNonOverlapping) {
  PropertyRegistry registry;
  const Registration registered = Register(registry, u"--x");
  const Registration declared = Declare(registry, u"--y");
  EXPECT_EQ(declared.get(), registry.Registration(u"--y"));
  EXPECT_EQ(registered.get(), registry.Registration(u"--x"));
}

TEST(PropertyRegistryTest, DeclareTwice) {
  PropertyRegistry registry;
  Declare(registry, u"--x");
  const Registration declared = Declare(registry, u"--x");
  EXPECT_EQ(declared.get(), registry.Registration(u"--x"));
}

TEST(PropertyRegistryTest, IsInRegisteredPropertySet) {
  PropertyRegistry registry;
  EXPECT_FALSE(registry.IsInRegisteredPropertySet(u"--x"));
  Register(registry, u"--x");
  EXPECT_TRUE(registry.IsInRegisteredPropertySet(u"--x"));
  Declare(registry, u"--y");
  EXPECT_FALSE(registry.IsInRegisteredPropertySet(u"--y"));
  Register(registry, u"--y");
  EXPECT_TRUE(registry.IsInRegisteredPropertySet(u"--y"));
}

TEST(PropertyRegistryTest, ActiveRegistrations) {
  PropertyRegistry registry;
  EXPECT_TRUE(registry.ActiveRegistrations().empty());
  const Registration x = Register(registry, u"--x");
  const Registration y = Register(registry, u"--y");
  Declare(registry, u"--y");
  const Registration z = Declare(registry, u"--z");
  const PropertyRegistry::RegistrationMap active =
      registry.ActiveRegistrations();
  EXPECT_EQ(3u, active.size());
  EXPECT_EQ(x.get(), active.at(u"--x").get());
  EXPECT_EQ(y.get(), active.at(u"--y").get());
  EXPECT_EQ(z.get(), active.at(u"--z").get());
}

TEST(PropertyRegistryTest, IsEmptyUntilRegisterProperty) {
  PropertyRegistry registry;
  EXPECT_TRUE(registry.IsEmpty());
  Register(registry, u"--x");
  EXPECT_FALSE(registry.IsEmpty());
}

TEST(PropertyRegistryTest, IsEmptyUntilDeclareProperty) {
  PropertyRegistry registry;
  EXPECT_TRUE(registry.IsEmpty());
  Declare(registry, u"--x");
  EXPECT_FALSE(registry.IsEmpty());
}

TEST(PropertyRegistryTest, Version) {
  PropertyRegistry registry;
  EXPECT_EQ(0u, registry.Version());
  Register(registry, u"--a");
  EXPECT_EQ(1u, registry.Version());
  Declare(registry, u"--c");
  EXPECT_EQ(2u, registry.Version());
  Declare(registry, u"--c");
  EXPECT_EQ(3u, registry.Version());
  registry.RemoveDeclaredProperties();
  EXPECT_EQ(4u, registry.Version());
  registry.RemoveDeclaredProperties();
  EXPECT_EQ(4u, registry.Version());
}

TEST(PropertyRegistryTest, RemoveDeclaredProperties) {
  PropertyRegistry registry;
  Declare(registry, u"--a");
  Register(registry, u"--b");
  registry.RemoveDeclaredProperties();
  EXPECT_FALSE(registry.Registration(u"--a"));
  EXPECT_TRUE(registry.Registration(u"--b"));
}

TEST(PropertyRegistryTest, WhatAPropertyRuleRegisters) {
  const scoped_refptr<const CssParserContext> context = MakeTestParserContext();
  const std::unique_ptr<StyleSheetRules> sheet = ParseStyleSheet(
      u"@property --x { syntax: '<length>+'; inherits: true; initial-value: "
      u"1px calc(1px + 2px) }"
      u"@property --y { syntax: '*'; inherits: false }",
      context);
  ASSERT_EQ(2u, sheet->child_rules.size());
  const auto registration = [&](size_t index) {
    return PropertyRegistration::ForDeclaredProperty(
        base::WrapRefCounted(
            static_cast<const StyleRuleProperty*>(
                sheet->child_rules[index].get())),
        *context);
  };
  const Registration x = registration(0);
  ASSERT_TRUE(x);
  EXPECT_TRUE(x->Inherits());
  EXPECT_EQ(u"<length>+", x->Syntax().ToString());
  EXPECT_EQ(u"1px calc(3px)", x->Initial()->CssText());
  EXPECT_EQ(sheet->child_rules[0].get(), x->PropertyRule());
  const Registration y = registration(1);
  ASSERT_TRUE(y);
  EXPECT_FALSE(y->Inherits());
  EXPECT_TRUE(y->Syntax().IsUniversal());
  EXPECT_FALSE(y->Initial());
}

}  // namespace

}  // namespace mitto
