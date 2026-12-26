// Copyright 2014 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2005, 2006, 2007, 2008, 2011, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2008 David Levin <levin@chromium.org>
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

#include "mitto/dom/animation/string_keyframe.h"

#include <stdint.h>

#include <algorithm>
#include <utility>

#include "base/check.h"
#include "base/memory/ptr_util.h"
#include "base/memory/ref_counted.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_value.h"
#include "mitto/dom/animation/animation_input_helpers.h"
#include "mitto/string_hasher.h"
#include "mitto/style/logical_property.h"

namespace mitto {

namespace {

// KeyTraits::kMinimumTableSize, and the bounds of HashTable.
constexpr size_t kMinimumBuckets = 8;
constexpr size_t kMaxLoad = 2;
constexpr size_t kMinLoad = 6;

// PropertyHandle::GetHash()
uint32_t HashOf(const CssPropertyName& name) {
  return name.IsCustomProperty() ? HashWideString24(name.custom_property_name())
                                 : static_cast<uint32_t>(name.id());
}

CssPropertyId ToPhysical(CssPropertyId id, WritingDirectionMode direction) {
  const CssProperty& property = CssProperty::Get(id);
  return property.IsLogical()
             ? ResolveSurrogate(property, direction.GetWritingMode(),
                                direction.Direction())
             : id;
}

}  // namespace

StringKeyframe::Input::Input(CssPropertyName property)
    : name(std::move(property)) {}

StringKeyframe::Input::Input(const Input&) = default;

StringKeyframe::Input::Input(Input&&) = default;

StringKeyframe::Input& StringKeyframe::Input::operator=(const Input&) = default;

StringKeyframe::Input& StringKeyframe::Input::operator=(Input&&) = default;

StringKeyframe::Input::~Input() = default;

std::u16string StringKeyframe::Input::CssText(
    const bindings::RuntimeFeatureSet& features) const {
  return longhands ? longhands->GetPropertyValue(name, features)
                   : value->CssText();
}

StringKeyframe::InputMap::InputMap() = default;

StringKeyframe::InputMap::InputMap(const InputMap&) = default;

StringKeyframe::InputMap::~InputMap() = default;

StringKeyframe::InputMap::Bucket::Bucket() = default;

StringKeyframe::InputMap::Bucket::Bucket(const Bucket&) = default;

StringKeyframe::InputMap::Bucket::Bucket(Bucket&&) = default;

StringKeyframe::InputMap::Bucket& StringKeyframe::InputMap::Bucket::operator=(
    Bucket&&) = default;

StringKeyframe::InputMap::Bucket::~Bucket() = default;

void StringKeyframe::InputMap::Set(Input input) {
  if (buckets_.empty()) {
    buckets_.resize(kMinimumBuckets);
  }
  Bucket& bucket = BucketFor(input.name);
  const bool is_new = !bucket.input;
  bucket.input = std::move(input);
  if (!is_new) {
    return;
  }
  ++size_;
  if (std::exchange(bucket.was_erased, false)) {
    --erased_count_;
  }
  // HashTable::ShouldExpand() and MustRehashInPlace()
  if ((size_ + erased_count_) * kMaxLoad >= buckets_.size()) {
    Rehash(size_ * kMinLoad < buckets_.size() * 2 ? buckets_.size()
                                                  : buckets_.size() * 2);
  }
}

void StringKeyframe::InputMap::Erase(const CssPropertyName& name) {
  if (buckets_.empty()) {
    return;
  }
  Bucket& bucket = BucketFor(name);
  if (!bucket.input) {
    return;
  }
  bucket.input.reset();
  bucket.was_erased = true;
  --size_;
  ++erased_count_;
  // HashTable::ShouldShrink()
  if (size_ * kMinLoad < buckets_.size() && buckets_.size() > kMinimumBuckets) {
    Rehash(buckets_.size() / 2);
  }
}

std::vector<const StringKeyframe::Input*> StringKeyframe::InputMap::InOrder()
    const {
  std::vector<const Input*> inputs;
  inputs.reserve(size_);
  for (const Bucket& bucket : buckets_) {
    if (bucket.input) {
      inputs.push_back(&*bucket.input);
    }
  }
  return inputs;
}

StringKeyframe::InputMap::Bucket& StringKeyframe::InputMap::BucketFor(
    const CssPropertyName& name) {
  const size_t mask = buckets_.size() - 1;
  Bucket* erased = nullptr;
  size_t index = HashOf(name) & mask;
  for (size_t probe_count = 1;; ++probe_count) {
    Bucket& bucket = buckets_[index];
    if (bucket.was_erased) {
      erased = &bucket;
    } else if (!bucket.input) {
      return erased ? *erased : bucket;
    } else if (bucket.input->name == name) {
      return bucket;
    }
    index = (index + probe_count) & mask;
  }
}

void StringKeyframe::InputMap::Rehash(size_t bucket_count) {
  std::vector<Bucket> old(bucket_count);
  old.swap(buckets_);
  erased_count_ = 0;
  for (Bucket& bucket : old) {
    if (bucket.input) {
      Bucket& target = BucketFor(bucket.input->name);
      target.input = std::move(bucket.input);
    }
  }
}

StringKeyframe::StringKeyframe() = default;

StringKeyframe::StringKeyframe(const StringKeyframe&) = default;

StringKeyframe::~StringKeyframe() = default;

bool StringKeyframe::SetPropertyValue(const CssPropertyName& property,
                                      std::u16string_view value,
                                      const CssParserContext& context) {
  using SetResult = MutableCssPropertyValueSet::SetResult;
  const auto values = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kHtmlStandardMode);
  Input input(property);
  if (property.IsCustomProperty()) {
    if (!value.empty() &&
        ParseCssValueForCustomProperty(
            *values, property.custom_property_name(), value,
            /*important=*/false, context,
            /*is_animation_tainted=*/true) == SetResult::kParseError) {
      return false;
    }
    input.value = values->GetPropertyCssValue(property);
  } else {
    DCHECK(!CssProperty::Get(property.id()).IsAnimationAffecting());
    if (!value.empty() &&
        ParseCssValue(*values, property.id(), value, /*important=*/false,
                      context) == SetResult::kParseError) {
      return false;
    }
    if (CssProperty::Get(property.id()).IsShorthand()) {
      // One set to the empty string is there with no longhands, as in Blink.
      input.longhands = values;
      input.is_logical =
          !values->empty() &&
          CssProperty::Get(values->Properties().front().PropertyId())
              .IsLogical();
    } else {
      input.value = values->GetPropertyCssValue(property);
      input.is_logical = CssProperty::Get(property.id()).IsLogical();
    }
  }
  if (!input.value && !input.longhands) {
    return true;
  }
  inputs_.Set(std::move(input));
  property_values_ = nullptr;
  return true;
}

void StringKeyframe::SetPropertyValue(const CssPropertyName& property,
                                      scoped_refptr<const CssValue> value) {
  DCHECK(value);
  DCHECK(property.IsCustomProperty() ||
         !(CssProperty::Get(property.id()).IsAnimationAffecting() ||
           CssProperty::Get(property.id()).IsShorthand() ||
           CssProperty::Get(property.id()).IsLogical()));
  Input input(property);
  input.value = std::move(value);
  inputs_.Set(std::move(input));
  property_values_ = nullptr;
}

void StringKeyframe::RemoveCustomProperty(const CssPropertyName& property) {
  DCHECK(property.IsCustomProperty());
  inputs_.Erase(property);
  property_values_ = nullptr;
}

bool StringKeyframe::HasLogicalProperty() const {
  return std::ranges::any_of(inputs_.InOrder(), &Input::is_logical);
}

bool StringKeyframe::SetLogicalPropertyResolutionContext(
    WritingDirectionMode writing_direction) {
  if (writing_direction_ == writing_direction) {
    return false;
  }
  writing_direction_ = writing_direction;
  if (!HasLogicalProperty()) {
    return false;
  }
  property_values_ = nullptr;
  return true;
}

base::span<const CssPropertyValue> StringKeyframe::PropertyValues() const {
  return EnsurePropertyValues().Properties();
}

std::unique_ptr<Keyframe> StringKeyframe::Clone() const {
  return CloneAsString();
}

std::unique_ptr<StringKeyframe> StringKeyframe::CloneAsString() const {
  return base::WrapUnique(new StringKeyframe(*this));
}

void StringKeyframe::AddScriptMembers(v8::Isolate* isolate,
                                      ScriptMembers& members) const {
  Keyframe::AddScriptMembers(isolate, members);
  const bindings::RuntimeFeatureSet& features =
      bindings::PerIsolateData::From(isolate)->features();
  for (const Input* const input : inputs_.InOrder()) {
    members.emplace_back(
        base::UTF16ToUTF8(CssPropertyToKeyframeAttribute(input->name)),
        bindings::ToV8String(isolate, input->CssText(features)));
  }
}

// static
bool StringKeyframe::HasLowerPriority(const Input* a, const Input* b) {
  if (a->IsShorthand() != b->IsShorthand()) {
    return a->IsShorthand();
  }
  if (a->is_logical != b->is_logical) {
    return a->is_logical;
  }
  // The shorthand that sets more longhands.
  return a->IsShorthand() && a->longhands->size() > b->longhands->size();
}

const CssPropertyValueSet& StringKeyframe::EnsurePropertyValues() const {
  if (property_values_) {
    return *property_values_;
  }

  const auto values = base::MakeRefCounted<MutableCssPropertyValueSet>(
      CssParserMode::kHtmlStandardMode);
  std::vector<const Input*> standard;
  for (const Input* const input : inputs_.InOrder()) {
    if (input->name.IsCustomProperty()) {
      values->SetLonghandProperty(CssPropertyValue(input->name, input->value));
    } else {
      standard.push_back(input);
    }
  }
  std::ranges::stable_sort(standard, &HasLowerPriority);

  const auto set_physical = [&](CssPropertyId id,
                                scoped_refptr<const CssValue> value) {
    values->SetLonghandProperty(CssPropertyValue(
        CssPropertyName(ToPhysical(id, writing_direction_)), std::move(value)));
  };
  for (const Input* const input : standard) {
    if (!input->IsShorthand()) {
      set_physical(input->name.id(), input->value);
    } else if (input->is_logical) {
      for (const CssPropertyValue& longhand : input->longhands->Properties()) {
        set_physical(longhand.PropertyId(), longhand.ValueRef());
      }
    } else {
      values->MergeAndOverrideOnConflict(*input->longhands);
    }
  }
  property_values_ = values;
  return *property_values_;
}

}  // namespace mitto
