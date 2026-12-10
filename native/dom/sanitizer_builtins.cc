// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Ported from Blink's SanitizerBuiltins and what its generated
// BuildDefaultConfig() and BuildBaselineConfig() make, from the tables that
// make_sanitizer_builtins.py writes.
//
// Upstream: third_party/blink/renderer/core/sanitizer/sanitizer_builtins.cc
// Upstream: third_party/blink/renderer/core/sanitizer/builtins_generate_config.py

#include "mitto/dom/sanitizer_builtins.h"

#include <optional>
#include <string>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/no_destructor.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/sanitizer_builtin_tables.h"

namespace mitto {

namespace {

namespace tables = sanitizer_builtin_tables;

SanitizerName NameOf(const tables::Name& name) {
  SanitizerName result{std::u16string(name.local_name), std::nullopt};
  if (!name.namespace_uri.empty()) {
    result.namespace_uri = std::u16string(name.namespace_uri);
  }
  return result;
}

SanitizerNameSet SetOf(base::span<const tables::Name> names) {
  SanitizerNameSet set;
  for (const tables::Name& name : names) {
    set.insert(NameOf(name));
  }
  return set;
}

}  // namespace

// static
const SanitizerConfiguration& SanitizerBuiltins::DefaultSafe() {
  static const base::NoDestructor<SanitizerConfiguration> default_safe([] {
    // Blink's BuildDefaultConfig(): elements, each with its attributes,
    // attributes, no processing instructions, and the booleans.
    SanitizerConfiguration configuration;
    configuration.allow_elements_.emplace();
    for (const tables::Element& element : tables::kDefaultElements) {
      const SanitizerName name = NameOf(element.name);
      configuration.allow_elements_->insert(name);
      configuration.allow_attrs_per_element_.insert_or_assign(
          name, SetOf(element.attributes));
    }
    configuration.allow_attrs_ = SetOf(tables::kDefaultAttributes);
    configuration.allow_processing_instructions_.emplace();
    configuration.data_attrs_ =
        tables::kDefaultDataAttributes
            ? SanitizerConfiguration::BoolWithAbsence::kTrue
            : SanitizerConfiguration::BoolWithAbsence::kFalse;
    configuration.comments_ =
        tables::kDefaultComments
            ? SanitizerConfiguration::BoolWithAbsence::kTrue
            : SanitizerConfiguration::BoolWithAbsence::kFalse;
    CHECK(configuration.IsValid());
    return configuration;
  }());
  return *default_safe;
}

// static
const SanitizerConfiguration& SanitizerBuiltins::DefaultUnsafe() {
  static const base::NoDestructor<SanitizerConfiguration> default_unsafe(
      SanitizerConfiguration::Empty());
  return *default_unsafe;
}

// static
const SanitizerConfiguration& SanitizerBuiltins::Baseline() {
  static const base::NoDestructor<SanitizerConfiguration> baseline([] {
    // Blink's BuildBaselineConfig(): remove lists only. Blink's constructor
    // takes the booleans as false, and leaves data attributes absent beside
    // a remove list of attributes.
    SanitizerConfiguration configuration;
    configuration.remove_elements_ = SetOf(tables::kBaselineRemoveElements);
    configuration.remove_attrs_ = SetOf(tables::kBaselineRemoveAttributes);
    configuration.remove_processing_instructions_.emplace();
    configuration.comments_ = SanitizerConfiguration::BoolWithAbsence::kFalse;
    CHECK(configuration.IsValid());
    return configuration;
  }());
  return *baseline;
}

// static
const SanitizerNameSet& SanitizerBuiltins::NonReplaceableElements() {
  static const base::NoDestructor<SanitizerNameSet> elements(SanitizerNameSet{
      {u"html", html_names::kXhtmlNamespace},
      {u"svg", html_names::kSvgNamespace},
      {u"math", html_names::kMathMlNamespace},
  });
  return *elements;
}

}  // namespace mitto
