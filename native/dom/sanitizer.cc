// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Ported from Blink's Sanitizer, with the specification's steps in its
// comments kept.
//
// Upstream: third_party/blink/renderer/core/sanitizer/sanitizer.cc

#include "mitto/dom/sanitizer.h"

#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/notreached.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/bindings/v8_sanitizer.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/processing_instruction.h"
#include "mitto/dom/qualified_name.h"
#include "mitto/dom/sanitizer_builtins.h"
#include "url/url_util.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// Blink's SanitizerAtomicStringLessThan(): null is the bottom element.
bool LessThan(const std::optional<std::u16string>& a,
              const std::optional<std::u16string>& b) {
  if (!b) {
    return false;
  }
  if (!a) {
    return true;
  }
  return *a < *b;
}

// Blink's getFrom(name, namespaceURI): a QualifiedName, whose empty namespace
// is null.
SanitizerName NameFrom(const std::u16string& local_name,
                       const std::optional<std::u16string>& namespace_uri) {
  SanitizerName name{local_name, namespace_uri};
  if (name.namespace_uri && name.namespace_uri->empty()) {
    name.namespace_uri.reset();
  }
  return name;
}

SanitizerName NameFrom(const bindings::SanitizerElementNamespace& element) {
  // `name` is required, and `namespace` has a default.
  return NameFrom(element.name.value_or(std::u16string()),
                  element.namespace_uri);
}

SanitizerName NameFrom(
    const bindings::DOMStringOrSanitizerElementNamespaceWithAttributes&
        element) {
  if (const auto* name = std::get_if<std::u16string>(&element)) {
    return NameFrom(*name, html_names::kXhtmlNamespace);
  }
  return NameFrom(
      std::get<bindings::SanitizerElementNamespaceWithAttributes>(element));
}

SanitizerName NameFrom(
    const bindings::DOMStringOrSanitizerElementNamespace& element) {
  if (const auto* name = std::get_if<std::u16string>(&element)) {
    return NameFrom(*name, html_names::kXhtmlNamespace);
  }
  return NameFrom(std::get<bindings::SanitizerElementNamespace>(element));
}

SanitizerName NameFrom(
    const bindings::DOMStringOrSanitizerAttributeNamespace& attribute) {
  if (const auto* name = std::get_if<std::u16string>(&attribute)) {
    return NameFrom(*name, std::nullopt);
  }
  const auto& attribute_namespace =
      std::get<bindings::SanitizerAttributeNamespace>(attribute);
  return NameFrom(attribute_namespace.name.value_or(std::u16string()),
                  attribute_namespace.namespace_uri);
}

std::u16string TargetFrom(
    const bindings::DOMStringOrSanitizerProcessingInstruction& pi) {
  if (const auto* target = std::get_if<std::u16string>(&pi)) {
    return *target;
  }
  return std::get<bindings::SanitizerProcessingInstruction>(pi).target.value_or(
      std::u16string());
}

bool StartsWithData(const SanitizerName& name) {
  return name.local_name.starts_with(u"data-");
}

bool Intersect(const SanitizerNameSet& a, const SanitizerNameSet& b) {
  // Walks the smaller set, so that IsValid() of many elements, each with an
  // attribute of its own, stays linear in the global list.
  const SanitizerNameSet& smaller = a.size() <= b.size() ? a : b;
  const SanitizerNameSet& larger = a.size() <= b.size() ? b : a;
  for (const SanitizerName& name : smaller) {
    if (larger.contains(name)) {
      return true;
    }
  }
  return false;
}

bool Intersect(const std::optional<SanitizerNameSet>& a,
               const SanitizerNameSet& b) {
  return a && Intersect(*a, b);
}

bool Intersect(const std::optional<SanitizerNameSet>& a,
               const std::optional<SanitizerNameSet>& b) {
  return a && b && Intersect(*a, *b);
}

bool Subset(const SanitizerNameSet& a, const SanitizerNameSet& b) {
  for (const SanitizerName& name : a) {
    if (!b.contains(name)) {
      return false;
    }
  }
  return true;
}

// Removes from `set` each name of `other`, as WTF's RemoveAll() does.
void RemoveAll(SanitizerNameSet& set, const SanitizerNameSet& other) {
  // Walks the smaller set, so that an element's few attributes take no walk of
  // a long global list.
  if (set.size() <= other.size()) {
    std::erase_if(set, [&other](const SanitizerName& name) {
      return other.contains(name);
    });
    return;
  }
  for (const SanitizerName& name : other) {
    set.erase(name);
  }
}

// What get() writes, with each object's members in the order of Blink's ToV8
// of a dictionary: the inherited ones first, each dictionary's by name.
class ConfigWriter {
 public:
  explicit ConfigWriter(v8::Isolate* isolate)
      : isolate_(isolate), context_(isolate->GetCurrentContext()) {}

  v8::Local<v8::Object> NewObject() const { return v8::Object::New(isolate_); }

  void Set(v8::Local<v8::Object> object,
           const char* key,
           v8::Local<v8::Value> value) const {
    // A new plain object takes each data property.
    object
        ->CreateDataProperty(context_,
                             bindings::ToV8StringFromUtf8(isolate_, key), value)
        .Check();
  }

  // SanitizerElementNamespace's and SanitizerAttributeNamespace's members.
  v8::Local<v8::Object> Name(const SanitizerName& name) const {
    v8::Local<v8::Object> object = NewObject();
    Set(object, "name", bindings::ToV8String(isolate_, name.local_name));
    Set(object, "namespace",
        bindings::ToV8NullableString(isolate_, name.namespace_uri));
    return object;
  }

  v8::Local<v8::Array> Names(const SanitizerNameSet& names) const {
    std::vector<v8::Local<v8::Value>> items;
    items.reserve(names.size());
    for (const SanitizerName& name : names) {
      items.push_back(Name(name));
    }
    return v8::Array::New(isolate_, items.data(), items.size());
  }

  v8::Local<v8::Array> Targets(const SanitizerTargetSet& targets) const {
    std::vector<v8::Local<v8::Value>> items;
    items.reserve(targets.size());
    for (const std::u16string& target : targets) {
      v8::Local<v8::Object> object = NewObject();
      Set(object, "target", bindings::ToV8String(isolate_, target));
      items.push_back(object);
    }
    return v8::Array::New(isolate_, items.data(), items.size());
  }

  v8::Local<v8::Boolean> Boolean(bool value) const {
    return v8::Boolean::New(isolate_, value);
  }

  v8::Isolate* isolate() const { return isolate_; }

 private:
  const raw_ptr<v8::Isolate> isolate_;
  const v8::Local<v8::Context> context_;
};

SanitizerName NameOf(const QualifiedName& name) {
  return {name.local_name, name.namespace_uri};
}

bool IsNamed(const Element& element,
             std::u16string_view namespace_uri,
             std::u16string_view local_name) {
  return element.NamespaceURI() == namespace_uri &&
         element.LocalName() == local_name;
}

const QualifiedName& HrefAttr() {
  static const base::NoDestructor<QualifiedName> name(
      QualifiedName{std::nullopt, u"href", std::nullopt});
  return *name;
}

// Blink's RemoveAttributeIfProtocolIsJavaScript(), with KURL's
// ProtocolIsJavaScript(): the scheme as //url finds it, ignoring leading
// spaces and controls, and its case.
void RemoveAttributeIfProtocolIsJavaScript(Element& element,
                                           const QualifiedName& attribute) {
  const std::u16string* const value = element.FindAttribute(attribute);
  if (value && url::FindAndCompareScheme(std::u16string_view(*value),
                                         "javascript", nullptr)) {
    element.RemoveAttribute(attribute);
  }
}

// Blink's RemoveAttributeIfValueIsHref(): an SVG animation of an attribute
// whose name parses as Document::ParseQualifiedName() parses an attribute's,
// with the local name href, whatever its prefix. A name that does not parse
// keeps it, as Blink's IGNORE_EXCEPTION drops the error.
void RemoveAttributeIfValueIsHref(Element& element,
                                  const QualifiedName& attribute) {
  const std::u16string* const value = element.FindAttribute(attribute);
  if (!value) {
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch ignore(isolate);
  bindings::ExceptionState exception_state(isolate);
  const std::optional<QualifiedName> name = QualifiedName::Parse(
      std::nullopt, *value, QualifiedName::ParsingMode::kAttribute,
      exception_state);
  if (name && name->local_name == u"href") {
    element.RemoveAttribute(attribute);
  }
}

// Blink's ReplaceWithChildren() of Sanitizer: the children before the node,
// then the node out.
void ReplaceWithChildren(Node& node) {
  Node* const parent = node.ParentNode();
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  while (Node* const child = node.FirstChild()) {
    bindings::ExceptionState exception_state(isolate);
    parent->InsertBefore(child, &node, exception_state);
  }
  bindings::ExceptionState exception_state(isolate);
  node.Remove(exception_state);
}

}  // namespace

bool SanitizerNameLess::operator()(const SanitizerName& a,
                                   const SanitizerName& b) const {
  // https://wicg.github.io/sanitizer-api/#sanitizerconfig-less-than-item
  return a.namespace_uri != b.namespace_uri
             ? LessThan(a.namespace_uri, b.namespace_uri)
             : a.local_name < b.local_name;
}

// static
SanitizerConfiguration SanitizerConfiguration::Empty() {
  SanitizerConfiguration configuration;
  configuration.remove_elements_.emplace();
  configuration.remove_attrs_.emplace();
  configuration.remove_processing_instructions_.emplace();
  DCHECK(configuration.IsValid());
  return configuration;
}

// static
std::optional<SanitizerConfiguration> SanitizerConfiguration::From(
    const bindings::SanitizerConfig& config,
    bool allow_comments_pis_and_data_attributes) {
  SanitizerConfiguration configuration;
  if (!configuration.SetFrom(config, allow_comments_pis_and_data_attributes)) {
    return std::nullopt;
  }
  return configuration;
}

// static
bool SanitizerConfiguration::IsEmpty(const bindings::SanitizerConfig* config) {
  return !config || (!config->elements && !config->remove_elements &&
                     !config->replace_with_children_elements &&
                     !config->processing_instructions &&
                     !config->remove_processing_instructions &&
                     !config->attributes && !config->remove_attributes &&
                     !config->comments && !config->data_attributes);
}

SanitizerConfiguration::SanitizerConfiguration() = default;
SanitizerConfiguration::SanitizerConfiguration(const SanitizerConfiguration&) =
    default;
SanitizerConfiguration& SanitizerConfiguration::operator=(
    const SanitizerConfiguration&) = default;
SanitizerConfiguration::SanitizerConfiguration(SanitizerConfiguration&&) =
    default;
SanitizerConfiguration& SanitizerConfiguration::operator=(
    SanitizerConfiguration&&) = default;
SanitizerConfiguration::~SanitizerConfiguration() = default;

bool SanitizerConfiguration::SetComments(bool allow) {
  const BoolWithAbsence old_comments = comments_;
  comments_ = allow ? BoolWithAbsence::kTrue : BoolWithAbsence::kFalse;
  return comments_ != old_comments;
}

bool SanitizerConfiguration::SetDataAttributes(bool allow) {
  const BoolWithAbsence old_data_attrs = data_attrs_;
  data_attrs_ = allow ? BoolWithAbsence::kTrue : BoolWithAbsence::kFalse;
  return data_attrs_ != old_data_attrs;
}

bool SanitizerConfiguration::RemoveUnsafe() {
  DCHECK(IsValidForModifiers());
  const SanitizerConfiguration& baseline = SanitizerBuiltins::Baseline();
  // Below, we rely on the baseline being expressed as allow-lists. Ensure that
  // this is so, given how important `removeUnsafe` is for the Sanitizer.
  CHECK(baseline.remove_elements_);
  CHECK(baseline.remove_attrs_);
  CHECK(!baseline.allow_elements_);
  CHECK(!baseline.replace_elements_);
  CHECK(!baseline.allow_attrs_);
  CHECK(baseline.allow_attrs_per_element_.empty());
  CHECK(baseline.remove_attrs_per_element_.empty());
  CHECK(!baseline.allow_processing_instructions_);
  CHECK(baseline.remove_processing_instructions_->empty());
  bool changed = false;
  for (const SanitizerName& name : *baseline.remove_elements_) {
    if (RemoveElement(name)) {
      changed = true;
    }
  }
  for (const SanitizerName& name : *baseline.remove_attrs_) {
    if (RemoveAttribute(name)) {
      changed = true;
    }
  }
  DCHECK(IsValidForModifiers());
  return changed;
}

v8::Local<v8::Object> SanitizerConfiguration::ToV8(v8::Isolate* isolate) const {
  // https://wicg.github.io/sanitizer-api/#dom-sanitizer-get
  //
  // The sets are kept in the specification's order already. SanitizerConfig's
  // members by name: attributes, comments, dataAttributes, elements,
  // processingInstructions, removeAttributes, removeElements,
  // removeProcessingInstructions, replaceWithChildrenElements.
  const ConfigWriter writer(isolate);
  v8::Local<v8::Object> config = writer.NewObject();
  if (allow_attrs_) {
    writer.Set(config, "attributes", writer.Names(*allow_attrs_));
  }
  if (comments_ != BoolWithAbsence::kAbsent) {
    writer.Set(config, "comments",
               writer.Boolean(comments_ == BoolWithAbsence::kTrue));
  }
  if (data_attrs_ != BoolWithAbsence::kAbsent) {
    writer.Set(config, "dataAttributes",
               writer.Boolean(data_attrs_ == BoolWithAbsence::kTrue));
  }
  if (allow_elements_) {
    std::vector<v8::Local<v8::Value>> elements;
    elements.reserve(allow_elements_->size());
    for (const SanitizerName& name : *allow_elements_) {
      // SanitizerElementNamespace's members, then attributes and
      // removeAttributes.
      v8::Local<v8::Object> element = writer.Name(name);
      const auto allow_iter = allow_attrs_per_element_.find(name);
      if (allow_iter != allow_attrs_per_element_.end()) {
        writer.Set(element, "attributes", writer.Names(allow_iter->second));
      }
      const auto remove_iter = remove_attrs_per_element_.find(name);
      if (remove_iter != remove_attrs_per_element_.end()) {
        writer.Set(element, "removeAttributes",
                   writer.Names(remove_iter->second));
      }
      if (allow_iter == allow_attrs_per_element_.end() &&
          remove_iter == remove_attrs_per_element_.end()) {
        writer.Set(element, "removeAttributes",
                   writer.Names(SanitizerNameSet()));
      }
      elements.push_back(element);
    }
    writer.Set(
        config, "elements",
        v8::Array::New(writer.isolate(), elements.data(), elements.size()));
  }
  if (allow_processing_instructions_) {
    writer.Set(config, "processingInstructions",
               writer.Targets(*allow_processing_instructions_));
  }
  if (remove_attrs_) {
    writer.Set(config, "removeAttributes", writer.Names(*remove_attrs_));
  }
  if (remove_elements_) {
    writer.Set(config, "removeElements", writer.Names(*remove_elements_));
  }
  if (remove_processing_instructions_) {
    writer.Set(config, "removeProcessingInstructions",
               writer.Targets(*remove_processing_instructions_));
  }
  if (replace_elements_) {
    writer.Set(config, "replaceWithChildrenElements",
               writer.Names(*replace_elements_));
  }
  return config;
}

// static
Sanitizer* Sanitizer::Create(
    const bindings::SanitizerConfigOrSanitizerPresets& configuration,
    bindings::ExceptionState& exception_state) {
  if (const auto* config =
          std::get_if<bindings::SanitizerConfig>(&configuration)) {
    std::optional<SanitizerConfiguration> from =
        ConfigurationFrom(config, Mode::kUnsafe, exception_state);
    if (!from) {
      return nullptr;
    }
    return bindings::MakeGarbageCollected<Sanitizer>(*std::move(from));
  }
  // The only preset is "default", which the bindings checked.
  CHECK(std::get<std::u16string>(configuration) == u"default");
  return bindings::MakeGarbageCollected<Sanitizer>(
      SanitizerBuiltins::DefaultSafe());
}

// static
std::optional<SanitizerConfiguration> Sanitizer::ConfigurationFrom(
    const bindings::SanitizerConfig* config,
    Mode mode,
    bindings::ExceptionState& exception_state) {
  if (!config) {
    // Default case: Set from builtin Sanitizer.
    return mode == Mode::kSafe ? SanitizerBuiltins::DefaultSafe()
                               : SanitizerBuiltins::DefaultUnsafe();
  }
  std::optional<SanitizerConfiguration> configuration =
      SanitizerConfiguration::From(*config, mode != Mode::kSafe);
  if (!configuration) {
    exception_state.ThrowTypeError("Invalid Sanitizer configuration.");
  }
  return configuration;
}

Sanitizer::Sanitizer(SanitizerConfiguration configuration)
    : configuration_(std::move(configuration)) {
  DCHECK(configuration_.IsValidForModifiers());
}

Sanitizer::~Sanitizer() = default;

const bindings::WrapperTypeInfo* Sanitizer::GetWrapperTypeInfo() const {
  return &bindings::V8Sanitizer::kWrapperTypeInfo;
}

v8::Local<v8::Object> Sanitizer::Get() const {
  // Blink converts the dictionary with the receiver's ScriptState, so that a
  // borrowed get() of another frame's Sanitizer makes its objects there.
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Context::Scope realm_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  return configuration_.ToV8(isolate);
}

bool Sanitizer::AllowElement(
    const bindings::DOMStringOrSanitizerElementNamespaceWithAttributes&
        element) {
  const SanitizerName name = NameFrom(element);
  const auto* element_with_attrs =
      std::get_if<bindings::SanitizerElementNamespaceWithAttributes>(&element);
  if (!element_with_attrs) {
    // Simple case: Only a string was given.
    return configuration_.AllowElement(name);
  }
  // General case: A dictionary with (maybe) per-element attribute lists.
  SanitizerNameSet element_allow_attrs;
  if (element_with_attrs->attributes) {
    for (const auto& attr : *element_with_attrs->attributes) {
      element_allow_attrs.insert(NameFrom(attr));
    }
  }
  SanitizerNameSet element_remove_attrs;
  if (element_with_attrs->remove_attributes) {
    for (const auto& attr : *element_with_attrs->remove_attributes) {
      element_remove_attrs.insert(NameFrom(attr));
    }
  }
  return configuration_.AllowElement(
      name, element_with_attrs->attributes ? &element_allow_attrs : nullptr,
      element_with_attrs->remove_attributes ? &element_remove_attrs : nullptr);
}

bool Sanitizer::RemoveElement(
    const bindings::DOMStringOrSanitizerElementNamespace& element) {
  return configuration_.RemoveElement(NameFrom(element));
}

bool Sanitizer::ReplaceElementWithChildren(
    const bindings::DOMStringOrSanitizerElementNamespace& element) {
  return configuration_.ReplaceElement(NameFrom(element));
}

bool Sanitizer::AllowAttribute(
    const bindings::DOMStringOrSanitizerAttributeNamespace& attribute) {
  return configuration_.AllowAttribute(NameFrom(attribute));
}

bool Sanitizer::RemoveAttribute(
    const bindings::DOMStringOrSanitizerAttributeNamespace& attribute) {
  return configuration_.RemoveAttribute(NameFrom(attribute));
}

bool Sanitizer::AllowProcessingInstruction(
    const bindings::DOMStringOrSanitizerProcessingInstruction& pi) {
  return configuration_.AllowProcessingInstruction(TargetFrom(pi));
}

bool Sanitizer::RemoveProcessingInstruction(
    const bindings::DOMStringOrSanitizerProcessingInstruction& pi) {
  return configuration_.RemoveProcessingInstruction(TargetFrom(pi));
}

bool Sanitizer::SetComments(bool allow) {
  return configuration_.SetComments(allow);
}

bool Sanitizer::SetDataAttributes(bool allow) {
  return configuration_.SetDataAttributes(allow);
}

bool Sanitizer::RemoveUnsafe() {
  return configuration_.RemoveUnsafe();
}

bool SanitizerConfiguration::AllowElement(const SanitizerName& name,
                                          SanitizerNameSet* allow_attrs,
                                          SanitizerNameSet* remove_attrs) {
  // https://wicg.github.io/sanitizer-api/#sanitizerconfig-allow-an-element
  DCHECK(IsValidForModifiers());
  // Step 1: Happens in caller. We reeceive a QualifiedName.
  // Step 2: If configuration["elements"] exists:
  if (allow_elements_) {
    // Step 2.1: Set modified to ... remove from replaceWithChildrenElements.
    const bool modified = replace_elements_ && replace_elements_->erase(name);
    // Step 2.2: Comment.
    // Step 2.3: If configuration[attributes] exists
    if (allow_attrs_) {
      // Step 2.3.1: If element[attributes] exists:
      if (allow_attrs) {
        // Step 2.3.1.1: Done by caller, since here we receive a set.
        // Step 2.3.1.2: Set attribute to the difference of ...
        RemoveAll(*allow_attrs, *allow_attrs_);
        // Step 2.3.1.3: If dataAttributes is true:
        if (data_attrs_ == BoolWithAbsence::kTrue) {
          std::erase_if(*allow_attrs, StartsWithData);
        }
      }
      // Step 2.3.2: If element[removeAttributes] exists:
      if (remove_attrs) {
        // Step 2.3.2.1: Remove dupes. Done by caller, since we receive a set.
        // Step 2.3.2.2: Set element to intersection.
        std::erase_if(*remove_attrs, [this](const SanitizerName& attr) {
          return !allow_attrs_->contains(attr);
        });
      }
    } else {
      // Step 2.4: Otherwise
      // Step 2.4.1: If element["attributes"] exists:
      if (allow_attrs) {
        // Step 2.4.1.1: Remove dupes. Done by caller, since we receive a set.
        // Step 2.4.1.2: Set attributes to the difference of...
        if (remove_attrs) {
          RemoveAll(*allow_attrs, *remove_attrs);
          // Step 2.4.1.3: Remove removeAttributes.
          remove_attrs = nullptr;
        }
        // Step 2.4.1.4: Set attribute to the difference of ...
        if (remove_attrs_) {
          RemoveAll(*allow_attrs, *remove_attrs_);
        }
      }
      // Step 2.4.2: If removeAttributes exists:
      if (remove_attrs) {
        // Step 2.4.2.1: Remove dupes. Done by caller, since we receive a set.
        // Step 2.4.2.2: Set removeAttributes to difference of...
        if (remove_attrs_) {
          RemoveAll(*remove_attrs, *remove_attrs_);
        }
      }
    }
    // Step 2.5: If configuration[elements] does not contain element:
    if (!allow_elements_->contains(name)) {
      allow_elements_->insert(name);
      if (allow_attrs) {
        allow_attrs_per_element_.insert_or_assign(name, *allow_attrs);
      }
      if (remove_attrs) {
        remove_attrs_per_element_.insert_or_assign(name, *remove_attrs);
      }
      DCHECK(IsValidForModifiers());
      return true;
    }
    // Step 2.6: Comment.
    // Step 2.7: Let current element be the item in configuration["elements"]
    // where item[name] equals element[name] and item[namespace] equals
    // element[namespace]. Step 2.8: If element equals current element then
    // return modified.
    auto it = allow_attrs_per_element_.find(name);
    bool attr_found = it != allow_attrs_per_element_.end();
    const bool allow_attrs_current_equal_new =
        allow_attrs ? (attr_found && *allow_attrs == it->second) : !attr_found;
    it = remove_attrs_per_element_.find(name);
    attr_found = it != remove_attrs_per_element_.end();
    const bool remove_attrs_current_equal_new =
        remove_attrs ? (attr_found && *remove_attrs == it->second)
                     : !attr_found;
    if (allow_attrs_current_equal_new && remove_attrs_current_equal_new) {
      return modified;
    }
    // Step 2.9 + 2.10: Remove + append element from configuration[elements]
    // The remove + append combo serves to update the attributes. Since here we
    // store them separately, we update those arrays instead.
    allow_attrs_per_element_.erase(name);
    if (allow_attrs) {
      allow_attrs_per_element_.insert_or_assign(name, *allow_attrs);
    }
    remove_attrs_per_element_.erase(name);
    if (remove_attrs) {
      remove_attrs_per_element_.insert_or_assign(name, *remove_attrs);
    }
    // Step 2.11: Return true
    DCHECK(IsValidForModifiers());
    return true;
  }
  DCHECK(remove_elements_);
  // Step 3: Otherwise.
  // Step 3.1 If element["attributes"] exists or element["removeAttributes"]
  // with default « » is not empty:
  if (allow_attrs || (remove_attrs && !remove_attrs->empty())) {
    // Step 3.1.1: The user agent may report a warning to the console that
    // this operation is not supported. Step 3.1.2: Return false.
    return false;
  }
  // Step 3.2: Set modified to ... remove from replaceWithChildrenElements.
  const bool modified = replace_elements_ && replace_elements_->erase(name);
  // Step 3.3: If removeElements does not contain element:
  if (!remove_elements_->contains(name)) {
    DCHECK(IsValidForModifiers());
    return modified;
  }
  // Step 3.4: Comment.
  // Step 3.5: Remove element from removeElements.
  remove_elements_->erase(name);
  // Step 3.6: Return true:
  DCHECK(IsValidForModifiers());
  return true;
}

bool SanitizerConfiguration::RemoveElement(const SanitizerName& name) {
  // https://wicg.github.io/sanitizer-api/#sanitizer-remove-an-element
  // Step 1: Assert: configuration is valid.
  DCHECK(IsValidForModifiers());
  // Step 2: Set element to the result of canonicalize a sanitizer element
  // with element. (Done in caller.)
  // Step 3: Set modified to the result of remove element from
  // configuration["replaceWithChildrenElements"].
  bool modified = replace_elements_ && replace_elements_->erase(name);
  // Step 4: If configuration["elements"] exists:
  if (allow_elements_) {
    // Step 4.1 - 4.3: [... remove element; return true if it was there ...]
    const bool name_removed = allow_elements_->erase(name);
    allow_attrs_per_element_.erase(name);
    remove_attrs_per_element_.erase(name);
    modified = modified || name_removed;
  } else {
    // Step 5: Otherwise.
    DCHECK(remove_elements_);
    // Step 5.1 - 5.3: [... add to removeElements; return if it was there ...]
    const bool name_added = remove_elements_->insert(name).second;
    modified = modified || name_added;
  }
  DCHECK(IsValidForModifiers());
  return modified;
}

bool SanitizerConfiguration::ReplaceElement(const SanitizerName& name) {
  // https://wicg.github.io/sanitizer-api/#sanitizer-replace-an-element-with-its-children
  // Step 1: Let configuration be this’s configuration.
  // Step 2: Assert: configuration is valid.
  DCHECK(IsValidForModifiers());
  // Step 3: Set element to the result of canonicalize a sanitizer element
  // with element. (Done by caller.)
  // Step 4: If the built-in non-replaceable elements list contains element,
  // return false.
  if (SanitizerBuiltins::NonReplaceableElements().contains(name)) {
    return false;
  }
  // Implementation from previous spec version. Is functionally identical to
  // current version:
  // Step 4: If configuration["replaceWithChildrenElements"] contains element:
  // Step 4.1: Return false.
  if (replace_elements_ && replace_elements_->contains(name)) {
    return false;
  }
  // Step 5: Remove element from configuration["removeElements"].
  if (remove_elements_) {
    remove_elements_->erase(name);
  }
  // Step 6: Remove element from configuration["elements"] list.
  if (allow_elements_) {
    allow_elements_->erase(name);
    allow_attrs_per_element_.erase(name);
    remove_attrs_per_element_.erase(name);
  }
  // Add element to configuration["replaceWithChildrenElements"].
  if (!replace_elements_) {
    replace_elements_.emplace();
  }
  replace_elements_->insert(name);
  // Step 8: Return true.
  DCHECK(IsValidForModifiers());
  return true;
}

bool SanitizerConfiguration::AllowAttribute(const SanitizerName& name) {
  DCHECK(IsValidForModifiers());
  // https://wicg.github.io/sanitizer-api/#sanitizer-allow-an-attribute
  // Step 1: Canonicalize name. (Done by caller. We receive a QName.)
  // Step 2: If configuration["attributes"] exists:
  if (allow_attrs_) {
    // Step 2.1: Comment: If we have a global allow-list, [...]
    // Step 2.2: If configuration["dataAttributes"] is true and [...]
    if (data_attrs_ == BoolWithAbsence::kTrue && !name.namespace_uri &&
        StartsWithData(name)) {
      return false;
    }
    // Step 2.3: If configuration["attributes"] contains attribute return false.
    if (allow_attrs_->contains(name)) {
      return false;
    }
    // Step 2.4: Comment: Fix-up per-element allow and remove lists.
    // Step 2.5: If configuration["elements"] exists:
    if (allow_elements_) {
      // Step 2.5.1: For each element in configuration["elements"]:
      // Step 2.5.1.1: If element["attributes"] with default « » contains
      // attribute:
      // Step 2.5.1.1.1: Remove attribute from element["attributes"].
      for (auto& [element, attrs] : allow_attrs_per_element_) {
        attrs.erase(name);
        // Step 2.5.1.2: Assert: element["removeAttributes"] with default « »
        // does not contain attribute.
      }
    }
    // Step 2.6: Append attribute to configuration["attributes"]
    allow_attrs_->insert(name);
    // Step 2.7: Return true.
    return true;
  }
  DCHECK(remove_attrs_);
  // Step 3: Otherwise
  // Step 3.1: Comment: If we have a global remove-list, we need to remove
  // attribute. Step 3.2: If configuration["removeAttributes"] does not
  // contain attribute: Step 3.2.1: Return false.
  if (!remove_attrs_->contains(name)) {
    return false;
  }
  // Step 3.3: Remove attribute from configuration["removeAttributes"].
  remove_attrs_->erase(name);
  // Step 3.4: Return true.
  return true;
}

bool SanitizerConfiguration::RemoveAttribute(const SanitizerName& name) {
  // https://wicg.github.io/sanitizer-api/#sanitizer-remove-an-attribute
  // Step 1: Set attribute to the result of canonicalize a sanitizer attribute
  // with attribute. Step 2: If configuration["attributes"] exists:
  if (allow_attrs_) {
    // Step 2.1: Comment: If we have a global allow-list, we need to add
    // attribute.
    // Step 2.2: Set |modified| to the result of remove attribute  from
    // |configuration|["{{SanitizerConfig/attributes}}"].
    bool modified = allow_attrs_->contains(name);
    // Step 2.3: Comment: Fix-up per-element allow and remove lists.
    // Step 2.4: If configuration["elements"] exists:
    if (allow_elements_) {
      // Step 2.4.1: For each element in configuration["elements"]:
      for (auto& [element, attrs] : allow_attrs_per_element_) {
        // Step 2.4.1.1: If element["attributes"] with default «» contains
        // attribute:
        if (attrs.erase(name)) {
          // Step 2.4.1.1.1: Set modified to true.
          // Step 2.4.1.1.2: Remove attribute from element["attributes"].
          modified = true;
        }
      }
      // ALso Step 2.4.1, For each element in configuration["elements"]
      for (auto& [element, attrs] : remove_attrs_per_element_) {
        // Step 2.4.1.2: If element["removeAttributes"] with default «» contains
        // attribute:
        if (attrs.contains(name)) {
          // Step 2.4.1.2.1: Assert: modified is true.
          CHECK(modified);
          // Step 2.4.1.2.2: Remove attribute from element["removeAttributes"].
          attrs.erase(name);
        }
      }
    }
    // Step 2.5: Remove attribute from configuration["attributes"].
    allow_attrs_->erase(name);
    // Step 2.6: Return true.
    return modified;
  }
  // Step 3: Otherwise:
  DCHECK(remove_attrs_);
  // Step 3.1: Comment: If we have a global remove-list, we need to add
  // attribute. Step 3.2: If configuration["removeAttributes"] contains
  // attribute return false.
  if (remove_attrs_->contains(name)) {
    return false;
  }
  // Step 3.3: Comment: Fix-up per-element allow and remove lists.
  // Step 3.4: If configuration["elements"] exists:
  if (allow_elements_) {
    // Step 3.4.1: For each element in configuration["elements"]:
    // Step 3.4.1.1: If element["attributes"] with default « » contains
    // attribute: Step 3.4.1.1.1: Remove attribute from element["attributes"].
    for (auto& [element, attrs] : allow_attrs_per_element_) {
      attrs.erase(name);
    }
    // Step 3.4.1.2:  If element["removeAttributes"] with default « » contains
    // attribute: Step 3.4.1.2.1: Remove attribute from
    // element["removeAttributes"].
    for (auto& [element, attrs] : remove_attrs_per_element_) {
      attrs.erase(name);
    }
  }
  // Step 3.5: Append attribute to configuration["removeAttributes"]
  remove_attrs_->insert(name);
  // Step 3.6: Return true.
  return true;
}

bool SanitizerConfiguration::AllowProcessingInstruction(
    const std::u16string& target) {
  if (allow_processing_instructions_) {
    return allow_processing_instructions_->insert(target).second;
  }
  DCHECK(remove_processing_instructions_);
  return remove_processing_instructions_->erase(target);
}

bool SanitizerConfiguration::RemoveProcessingInstruction(
    const std::u16string& target) {
  if (allow_processing_instructions_) {
    return allow_processing_instructions_->erase(target);
  }
  DCHECK(remove_processing_instructions_);
  return remove_processing_instructions_->insert(target).second;
}

bool SanitizerConfiguration::SetFrom(
    const bindings::SanitizerConfig& config,
    bool allow_comments_pis_and_data_attributes) {
  // https://wicg.github.io/sanitizer-api/#configuration-set
  //
  // Since our internal representation is quite different from the external
  // one, the structure here is quite different from the spec text.
  // This method assumes a newly constructed instance.
  CHECK(!allow_elements_);
  CHECK(!remove_elements_);
  CHECK(!replace_elements_);
  CHECK(!allow_attrs_);
  CHECK(!remove_attrs_);
  CHECK(!allow_processing_instructions_);
  CHECK(!remove_processing_instructions_);
  CHECK(allow_attrs_per_element_.empty());
  CHECK(remove_attrs_per_element_.empty());

  // The spec checks that no duplicate entries exist. We solve that here by
  // keeping track of whether all set insertion were new entries.
  bool all_new_entries = true;
  if (config.elements) {
    allow_elements_ = SanitizerNameSet();
    for (const auto& element : *config.elements) {
      const SanitizerName element_name = NameFrom(element);
      all_new_entries &= allow_elements_->insert(element_name).second;
      const auto* with_attrs =
          std::get_if<bindings::SanitizerElementNamespaceWithAttributes>(
              &element);
      if (!with_attrs) {
        continue;
      }
      if (with_attrs->attributes) {
        SanitizerNameSet attrs_per_element;
        for (const auto& attribute : *with_attrs->attributes) {
          all_new_entries &=
              attrs_per_element.insert(NameFrom(attribute)).second;
        }
        // An element named twice keeps its first lists, as WTF's insert().
        allow_attrs_per_element_.insert({element_name, attrs_per_element});
      }
      if (with_attrs->remove_attributes) {
        SanitizerNameSet attrs_per_element;
        for (const auto& attribute : *with_attrs->remove_attributes) {
          all_new_entries &=
              attrs_per_element.insert(NameFrom(attribute)).second;
        }
        remove_attrs_per_element_.insert({element_name, attrs_per_element});
      }
    }
  }
  if (config.remove_elements) {
    remove_elements_ = SanitizerNameSet();
    for (const auto& element : *config.remove_elements) {
      all_new_entries &= remove_elements_->insert(NameFrom(element)).second;
    }
  }
  if (config.replace_with_children_elements) {
    replace_elements_.emplace();
    for (const auto& element : *config.replace_with_children_elements) {
      all_new_entries &= replace_elements_->insert(NameFrom(element)).second;
    }
  }
  if (config.attributes) {
    allow_attrs_ = SanitizerNameSet();
    for (const auto& attribute : *config.attributes) {
      all_new_entries &= allow_attrs_->insert(NameFrom(attribute)).second;
    }
  }
  if (config.remove_attributes) {
    remove_attrs_ = SanitizerNameSet();
    for (const auto& attribute : *config.remove_attributes) {
      all_new_entries &= remove_attrs_->insert(NameFrom(attribute)).second;
    }
  }
  if (config.processing_instructions) {
    allow_processing_instructions_ = SanitizerTargetSet();
    for (const auto& pi : *config.processing_instructions) {
      all_new_entries &=
          allow_processing_instructions_->insert(TargetFrom(pi)).second;
    }
  }
  if (config.remove_processing_instructions) {
    remove_processing_instructions_ = SanitizerTargetSet();
    for (const auto& pi : *config.remove_processing_instructions) {
      all_new_entries &=
          remove_processing_instructions_->insert(TargetFrom(pi)).second;
    }
  }
  SetComments(config.comments.value_or(allow_comments_pis_and_data_attributes));
  if (allow_attrs_ || config.data_attributes) {
    SetDataAttributes(config.data_attributes.value_or(
        allow_comments_pis_and_data_attributes));
  }

  // https://wicg.github.io/sanitizer-api/#sanitizer-canonicalize-the-configuration,
  // steps 1 + 2.
  if (!config.elements && !config.remove_elements) {
    remove_elements_ = SanitizerNameSet();
  }
  if (!config.attributes && !config.remove_attributes) {
    remove_attrs_ = SanitizerNameSet();
  }
  // step 3:
  if (!allow_processing_instructions_ && !remove_processing_instructions_) {
    if (allow_comments_pis_and_data_attributes) {
      remove_processing_instructions_ = SanitizerTargetSet();
    } else {
      allow_processing_instructions_ = SanitizerTargetSet();
    }
  }
  return all_new_entries && IsValid();
}

bool SanitizerConfiguration::IsValid() const {
  return IsValid(/*check_data_attributes=*/true);
}

bool SanitizerConfiguration::IsValidForModifiers() const {
  return IsValid(/*check_data_attributes=*/false);
}

bool SanitizerConfiguration::IsValid(bool check_data_attributes) const {
  // https://html.spec.whatwg.org/#dom-sanitizerconfig-valid
  // Step 1+2: [..] either an elements or a removeElements key, but not both.
  DCHECK(allow_elements_ || remove_elements_);
  if (allow_elements_ && remove_elements_) {
    return false;
  }
  // Step 3+4: [..] Either PI or removePI, but not both.
  DCHECK(allow_processing_instructions_ || remove_processing_instructions_);
  if (allow_processing_instructions_ && remove_processing_instructions_) {
    return false;
  }
  // Step 5+6: [..] either an attributes or a removeAttributes key, but not
  // both.
  DCHECK(allow_attrs_ || remove_attrs_);
  if (allow_attrs_ && remove_attrs_) {
    return false;
  }
  // Step 7: Assert. (Not meaningful here, since we use QNames.)
  // Step 8-14: No duplicates. Not meaningful here, because we use sets.
  // Step 15.1: For each element of config["replaceWithChildrenElements"]:
  //         If the built-in non-replaceable elements list contains element,
  //         then return false.
  if (Intersect(replace_elements_,
                SanitizerBuiltins::NonReplaceableElements())) {
    return false;
  }
  // Step 15.2: Intersection elements + replace elements
  if (Intersect(allow_elements_, replace_elements_)) {
    return false;
  }
  // Step 15.3: Intersection remove elements + replace elements.
  if (Intersect(remove_elements_, replace_elements_)) {
    return false;
  }
  // Step 16: If config[attributes] exists:
  if (allow_attrs_) {
    // Step 16.1: Assertion.
    // Step 16.2: If config[elements] exists:
    if (allow_elements_) {
      // Step 16.2.1: For each element of config[elements]:
      for (const SanitizerName& element : *allow_elements_) {
        // Step 16.2.1.1: [No dupes:] element[attributes] +
        //   element[removeAttributes] (Not meaningful here, since we use
        //   sets.)
        // Step 16.2.1.2: The intersection of config[attributes] and
        //   element[attributes] [..] is empty.
        const auto it_allow = allow_attrs_per_element_.find(element);
        if (it_allow != allow_attrs_per_element_.end() &&
            Intersect(allow_attrs_, it_allow->second)) {
          return false;
        }
        // Step 16.2.1.3: element[removeAttributes] [..] is a subset of
        // config[attributes]
        const auto it_remove = remove_attrs_per_element_.find(element);
        if (it_remove != remove_attrs_per_element_.end() &&
            !Subset(it_remove->second, *allow_attrs_)) {
          return false;
        }
        // Step 16.2.1.4: If dataAttributes exists and dataAttributes is true:
        // Step 16.2.1.5: element[attributes] does not contain a custom data
        // attribute.
        if (check_data_attributes && data_attrs_ == BoolWithAbsence::kTrue &&
            it_allow != allow_attrs_per_element_.end()) {
          for (const SanitizerName& attr : it_allow->second) {
            if (StartsWithData(attr)) {
              return false;
            }
          }
        }
      }
    }
    // Step 16.3: If dataAttributes is true and attributes contains a data
    // attribute.
    if (check_data_attributes && data_attrs_ == BoolWithAbsence::kTrue) {
      for (const SanitizerName& attr : *allow_attrs_) {
        if (StartsWithData(attr)) {
          return false;
        }
      }
    }
  }
  // Step 17: Otherwise (if config[removeAttributes] exists):
  if (remove_attrs_) {
    // Step 17.1 + 17.1.1: If config[elements] exists, then for each element of
    // config[elements]:
    if (allow_elements_) {
      for (const SanitizerName& element : *allow_elements_) {
        const auto it_allow = allow_attrs_per_element_.find(element);
        const auto it_remove = remove_attrs_per_element_.find(element);
        const bool has_allow = it_allow != allow_attrs_per_element_.end();
        const bool has_remove = it_remove != remove_attrs_per_element_.end();
        // Step 17.1.1.1: Not both element[attributes] and
        // element[removeAttributes] exist.
        if (has_allow && has_remove) {
          return false;
        }
        // Step 17.1.1.2: [No dupes.] (Not meaningful, since we're using sets.)
        // Step 17.1.1.3: The intersection of config[removeAttributes] and
        //   element[attributes] [..] is empty.
        if (has_allow && Intersect(remove_attrs_, it_allow->second)) {
          return false;
        }
        // Step 17.1.1.4: The intersection of config[removeAttributes] and
        //   element[removeAttributes] [..] is empty.
        if (has_remove && Intersect(remove_attrs_, it_remove->second)) {
          return false;
        }
      }
    }
    // Step 17.2: config[dataAttributes] does not exist.
    if (check_data_attributes && data_attrs_ != BoolWithAbsence::kAbsent) {
      return false;
    }
  }
  return true;
}

bool SanitizerConfiguration::IsElementAllowed(const SanitizerName& name) const {
  if (remove_elements_ && remove_elements_->contains(name)) {
    return false;
  }
  if (replace_elements_ && replace_elements_->contains(name)) {
    return false;
  }
  if (allow_elements_ && !allow_elements_->contains(name)) {
    return false;
  }
  return true;
}

bool SanitizerConfiguration::KeepAttribute(
    const SanitizerNameSet* allow_per_element,
    const SanitizerNameSet* remove_per_element,
    const SanitizerName& attribute) const {
  if (remove_per_element && remove_per_element->contains(attribute)) {
    return false;
  }
  if (allow_attrs_ && allow_attrs_->contains(attribute)) {
    return true;
  }
  if (allow_per_element && allow_per_element->contains(attribute)) {
    return true;
  }
  if (remove_attrs_ && remove_attrs_->contains(attribute)) {
    return false;
  }
  if (allow_attrs_ && !attribute.namespace_uri && StartsWithData(attribute)) {
    return data_attrs_ == BoolWithAbsence::kTrue;
  }
  return !allow_attrs_ && !allow_per_element;
}

void SanitizerConfiguration::SanitizeElement(Element& element) const {
  // https://wicg.github.io/sanitizer-api/#sanitize-core, Step 1.5.8 +
  // 1.5.9.1-4: the attributes of an element that stays.
  const SanitizerName element_name = NameOf(element.TagQName());
  const auto allow_iter = allow_attrs_per_element_.find(element_name);
  const SanitizerNameSet* const allow_per_element =
      allow_iter == allow_attrs_per_element_.end() ? nullptr
                                                   : &allow_iter->second;
  const auto remove_iter = remove_attrs_per_element_.find(element_name);
  const SanitizerNameSet* const remove_per_element =
      remove_iter == remove_attrs_per_element_.end() ? nullptr
                                                     : &remove_iter->second;
  // The names first, as removing changes the list.
  std::vector<QualifiedName> names;
  names.reserve(element.attributes().size());
  for (const Element::Attribute& attribute : element.attributes()) {
    names.push_back(attribute.name);
  }
  for (const QualifiedName& name : names) {
    if (!KeepAttribute(allow_per_element, remove_per_element, NameOf(name))) {
      element.RemoveAttribute(name);
    }
  }
}

void SanitizerConfiguration::SanitizeJavascriptNavigationAttributes(
    Element& element,
    Mode mode) const {
  // Special treatment of javascript: URLs when used for navigation.
  // https://wicg.github.io/sanitizer-api/#sanitize-core, Steps 1.5.9.5
  if (mode == Mode::kUnsafe) {
    return;
  }
  static const base::NoDestructor<QualifiedName> xlink_href(
      QualifiedName{std::nullopt, u"href", html_names::kXlinkNamespace});
  // Attributes that trigger navigation:
  if (IsNamed(element, html_names::kXhtmlNamespace, u"a") ||
      IsNamed(element, html_names::kXhtmlNamespace, u"area") ||
      IsNamed(element, html_names::kXhtmlNamespace, u"base")) {
    RemoveAttributeIfProtocolIsJavaScript(element, HrefAttr());
  } else if (IsNamed(element, html_names::kSvgNamespace, u"a") ||
             element.NamespaceURI() == html_names::kMathMlNamespace) {
    RemoveAttributeIfProtocolIsJavaScript(element, HrefAttr());
    RemoveAttributeIfProtocolIsJavaScript(element, *xlink_href);
  } else if (IsNamed(element, html_names::kXhtmlNamespace, u"button") ||
             IsNamed(element, html_names::kXhtmlNamespace, u"input")) {
    RemoveAttributeIfProtocolIsJavaScript(
        element, QualifiedName{std::nullopt, u"formaction", std::nullopt});
  } else if (IsNamed(element, html_names::kXhtmlNamespace, u"form")) {
    RemoveAttributeIfProtocolIsJavaScript(
        element, QualifiedName{std::nullopt, u"action", std::nullopt});
  } else if (IsNamed(element, html_names::kXhtmlNamespace, u"iframe")) {
    RemoveAttributeIfProtocolIsJavaScript(
        element, QualifiedName{std::nullopt, u"src", std::nullopt});
    // SVG animations of navigating attributes:
  } else if (IsNamed(element, html_names::kSvgNamespace, u"animate") ||
             IsNamed(element, html_names::kSvgNamespace, u"animateTransform") ||
             IsNamed(element, html_names::kSvgNamespace, u"set")) {
    RemoveAttributeIfValueIsHref(
        element, QualifiedName{std::nullopt, u"attributeName", std::nullopt});
  }
}

SanitizerConfiguration::Action SanitizerConfiguration::ActionForNode(
    const Node& node) const {
  switch (node.GetNodeType()) {
    case Node::kElementNode: {
      // Step 5: Child implements Element.
      const SanitizerName name =
          NameOf(static_cast<const Element&>(node).TagQName());
      if (replace_elements_ && replace_elements_->contains(name)) {
        // See: crbug.com/476333990.
        CHECK(!SanitizerBuiltins::NonReplaceableElements().contains(name));
        // Step 5.2: If [...configuration["replaceWithChildrenElements"]...]
        return Action::kReplaceWithChildren;
      }
      if (allow_elements_) {
        // Step 5.3: If configuration["elements"] exists: [...]
        return allow_elements_->contains(name) ? Action::kKeepElement
                                               : Action::kDrop;
      }
      // Step 5.4: Otherwise, removeElements.
      DCHECK(remove_elements_);
      return remove_elements_->contains(name) ? Action::kDrop
                                              : Action::kKeepElement;
    }
    case Node::kCommentNode:
      return comments_ == BoolWithAbsence::kTrue ? Action::kKeep
                                                 : Action::kDrop;
    case Node::kProcessingInstructionNode: {
      const std::u16string& target =
          static_cast<const ProcessingInstruction&>(node).Target();
      if (allow_processing_instructions_) {
        return allow_processing_instructions_->contains(target) ? Action::kKeep
                                                                : Action::kDrop;
      }
      DCHECK(remove_processing_instructions_);
      return remove_processing_instructions_->contains(target) ? Action::kDrop
                                                               : Action::kKeep;
    }
    case Node::kTextNode:
      // Step 3: If child implements Text, then continue.
      return Action::kKeep;
    case Node::kDocumentTypeNode:
      // Step 2: If child implement DocumentType, then continue.
      return Action::kKeep;
    default:
      // Step 1: Assert: child implements Text, Comment, Element, DocType.
      NOTREACHED();
  }
}

void SanitizerConfiguration::ProcessElement(Element& element, Mode mode) const {
  SanitizeElement(element);
  SanitizeJavascriptNavigationAttributes(element, mode);
}

SanitizerConfiguration::Action SanitizerConfiguration::SanitizeSingleNode(
    Node& node,
    Mode mode) const {
  const Action action = ActionForNode(node);
  if (action == Action::kKeepElement) {
    ProcessElement(static_cast<Element&>(node), mode);
    return Action::kKeep;
  }
  return action;
}

bool SanitizerConfiguration::AllowIsAttribute(
    const SanitizerName& element_name) const {
  if (!IsElementAllowed(element_name)) {
    return false;
  }
  const auto allow_iter = allow_attrs_per_element_.find(element_name);
  const auto remove_iter = remove_attrs_per_element_.find(element_name);
  return KeepAttribute(
      allow_iter == allow_attrs_per_element_.end() ? nullptr
                                                   : &allow_iter->second,
      remove_iter == remove_attrs_per_element_.end() ? nullptr
                                                     : &remove_iter->second,
      SanitizerName{u"is", std::nullopt});
}

// static
StreamingSanitizer StreamingSanitizer::Create(
    SanitizerConfiguration configuration,
    SanitizerConfiguration::Mode mode) {
  if (mode == SanitizerConfiguration::Mode::kSafe) {
    configuration.RemoveUnsafe();
  }
  return {std::move(configuration), mode};
}

void StreamingSanitizer::DidParseDocument(Document& document) const {
  Element* const root = document.DocumentElement();
  CHECK(root);
  switch (configuration.ActionForNode(*root)) {
    case SanitizerConfiguration::Action::kKeepElement:
      configuration.ProcessElement(*root, mode);
      break;
    case SanitizerConfiguration::Action::kReplaceWithChildren:
      ReplaceWithChildren(*root);
      break;
    case SanitizerConfiguration::Action::kDrop: {
      bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
      root->Remove(exception_state);
      break;
    }
    case SanitizerConfiguration::Action::kKeep:
      NOTREACHED();
  }
}

}  // namespace mitto
