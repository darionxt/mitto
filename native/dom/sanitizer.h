// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Sanitizer API's Sanitizer, as Blink's: a configuration of the elements,
// attributes, comments, processing instructions and data attributes that the
// safe and unsafe HTML-setting methods keep, which a page makes from a
// SanitizerConfig or the "default" preset, reads with get(), and changes with
// its modifiers, as the specification's algorithms change it:
// https://wicg.github.io/sanitizer-api/
//
// The configuration is a SanitizerConfiguration, which a Sanitizer holds, and
// which the built-ins are without a page's object, as Blink's Sanitizer holds
// the same members (sanitizer_builtins.h). Names match on their local name and
// namespace, never on a prefix, as Blink's SanitizerNameHashTraits match them.
// get() lists each set in the specification's order, which Blink's Sorted()
// gives: by namespace, no namespace first, then by local name, each by code
// unit.
//
// Upstream: third_party/blink/renderer/core/sanitizer/sanitizer.h
// Upstream: third_party/blink/renderer/core/sanitizer/sanitizer.cc
// Upstream: third_party/blink/renderer/core/sanitizer/sanitizer_names.h

#ifndef MITTO_DOM_SANITIZER_H_
#define MITTO_DOM_SANITIZER_H_

#include <map>
#include <optional>
#include <set>
#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

// An element's or an attribute's name as the Sanitizer keeps it: a local name
// and a namespace, null for none and never empty, as Blink's QualifiedName
// makes an empty one null.
struct SanitizerName {
  friend bool operator==(const SanitizerName&, const SanitizerName&) = default;

  std::u16string local_name;
  std::optional<std::u16string> namespace_uri;
};

// The specification's "less than item", which Blink's SanitizerQNameLessThan()
// has: by namespace, then by local name, null below every string and strings
// by code unit. Two names match when neither is less, as only their local
// names and namespaces count.
struct SanitizerNameLess {
  bool operator()(const SanitizerName& a, const SanitizerName& b) const;
};

using SanitizerNameSet = std::set<SanitizerName, SanitizerNameLess>;
using SanitizerNameMap =
    std::map<SanitizerName, SanitizerNameSet, SanitizerNameLess>;
// Processing instructions' targets, by code unit.
using SanitizerTargetSet = std::set<std::u16string>;

// What a Sanitizer holds: Blink's Sanitizer's members and the algorithms on
// them. An absent member is empty, as Blink's null pointer, absent map entry
// or kAbsent is.
class SanitizerConfiguration {
 public:
  enum class Mode { kSafe, kUnsafe };

  // Blink's CreateEmpty(): no list but empty remove lists, so it keeps all.
  static SanitizerConfiguration Empty();
  // The specification's "set a configuration", as Blink's setFrom() of a
  // SanitizerConfig: empty for one that is not valid or names an item twice.
  // `allow_comments_pis_and_data_attributes` is the default of what the
  // configuration leaves out, true for the unsafe methods and the
  // constructor.
  static std::optional<SanitizerConfiguration> From(
      const bindings::SanitizerConfig& config,
      bool allow_comments_pis_and_data_attributes);
  // Whether `config` names nothing, as Blink's IsEmpty() asks.
  static bool IsEmpty(const bindings::SanitizerConfig* config);

  SanitizerConfiguration();
  SanitizerConfiguration(const SanitizerConfiguration&);
  SanitizerConfiguration& operator=(const SanitizerConfiguration&);
  SanitizerConfiguration(SanitizerConfiguration&&);
  SanitizerConfiguration& operator=(SanitizerConfiguration&&);
  ~SanitizerConfiguration();

  // What the modifiers do, as Blink's internal versions of them take names.
  bool AllowElement(const SanitizerName& name,
                    SanitizerNameSet* allow_attrs = nullptr,
                    SanitizerNameSet* remove_attrs = nullptr);
  bool RemoveElement(const SanitizerName& name);
  bool ReplaceElement(const SanitizerName& name);
  bool AllowAttribute(const SanitizerName& name);
  bool RemoveAttribute(const SanitizerName& name);
  bool AllowProcessingInstruction(const std::u16string& target);
  bool RemoveProcessingInstruction(const std::u16string& target);
  bool SetComments(bool allow);
  bool SetDataAttributes(bool allow);
  // Removes what the built-in baseline says runs scripts.
  bool RemoveUnsafe();

  // get(): a SanitizerConfig, made in the current context.
  v8::Local<v8::Object> ToV8(v8::Isolate* isolate) const;

  // The specification's "valid" configuration, as Blink's isValid().
  bool IsValid() const;

 private:
  // IsValid() but for its steps on data attributes, 16.2.1.5, 16.3 and 17.2,
  // which setDataAttributes() may break, as in Chrome, whose release builds
  // check no configuration after it is set: what each modifier keeps.
  bool IsValidForModifiers() const;
  bool IsValid(bool check_data_attributes) const;

  friend class Sanitizer;
  friend class SanitizerBuiltins;

  enum class BoolWithAbsence { kAbsent, kTrue, kFalse };

  bool SetFrom(const bindings::SanitizerConfig& config,
               bool allow_comments_pis_and_data_attributes);

  std::optional<SanitizerNameSet> allow_elements_;
  std::optional<SanitizerNameSet> remove_elements_;
  std::optional<SanitizerNameSet> replace_elements_;
  std::optional<SanitizerNameSet> allow_attrs_;
  std::optional<SanitizerNameSet> remove_attrs_;
  SanitizerNameMap allow_attrs_per_element_;
  SanitizerNameMap remove_attrs_per_element_;
  std::optional<SanitizerTargetSet> allow_processing_instructions_;
  std::optional<SanitizerTargetSet> remove_processing_instructions_;
  BoolWithAbsence data_attrs_ = BoolWithAbsence::kAbsent;
  BoolWithAbsence comments_ = BoolWithAbsence::kAbsent;
};

class Sanitizer final : public bindings::ScriptWrappable {
 public:
  using Mode = SanitizerConfiguration::Mode;

  // `new Sanitizer(configuration)`, whose default is "default".
  static Sanitizer* Create(
      const bindings::SanitizerConfigOrSanitizerPresets& configuration,
      bindings::ExceptionState& exception_state);
  // The configuration of `config` for setHTML() and its kin in `mode`, or the
  // built-in default of `mode` for none, as Blink's Create(config, mode).
  // Throws Blink's TypeError and gives nothing for one that is not valid.
  static std::optional<SanitizerConfiguration> ConfigurationFrom(
      const bindings::SanitizerConfig* config,
      Mode mode,
      bindings::ExceptionState& exception_state);

  // A Sanitizer of `configuration`: a new one's, which From() checked in
  // full, or a copy of another Sanitizer's, which its modifiers may have left
  // valid for modifiers alone, as Blink's Clone() copies it.
  explicit Sanitizer(SanitizerConfiguration configuration);
  ~Sanitizer() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  const SanitizerConfiguration& configuration() const { return configuration_; }

  // The members of the interface.
  v8::Local<v8::Object> Get() const;
  bool AllowElement(
      const bindings::DOMStringOrSanitizerElementNamespaceWithAttributes&
          element);
  bool RemoveElement(
      const bindings::DOMStringOrSanitizerElementNamespace& element);
  bool ReplaceElementWithChildren(
      const bindings::DOMStringOrSanitizerElementNamespace& element);
  bool AllowProcessingInstruction(
      const bindings::DOMStringOrSanitizerProcessingInstruction& pi);
  bool RemoveProcessingInstruction(
      const bindings::DOMStringOrSanitizerProcessingInstruction& pi);
  bool AllowAttribute(
      const bindings::DOMStringOrSanitizerAttributeNamespace& attribute);
  bool RemoveAttribute(
      const bindings::DOMStringOrSanitizerAttributeNamespace& attribute);
  bool SetComments(bool allow);
  bool SetDataAttributes(bool allow);
  bool RemoveUnsafe();

 private:
  SanitizerConfiguration configuration_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SANITIZER_H_
