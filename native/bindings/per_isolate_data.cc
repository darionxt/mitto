// Copyright (C) 2009 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/bindings/per_isolate_data.h"

#include <stdint.h>

#include <utility>

#include "base/check.h"
#include "base/memory/ptr_util.h"
#include "mitto/bindings/exception_context.h"
#include "mitto/bindings/idl_member_installer.h"
#include "mitto/bindings/interface_table.h"
#include "mitto/bindings/known_gap.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_conversions.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-external.h"
#include "v8/include/v8-isolate.h"

namespace mitto::bindings {

namespace {

// The isolate's embedder data slot that holds the PerIsolateData.
constexpr uint32_t kDataSlot = 0;

}  // namespace

// static
std::unique_ptr<PerIsolateData> PerIsolateData::Create(
    v8::Isolate* isolate,
    RuntimeFeatureSet features) {
  CHECK(!isolate->GetData(kDataSlot));
  auto data =
      base::WrapUnique(new PerIsolateData(isolate, std::move(features)));
  isolate->SetData(kDataSlot, data.get());
  SetUpExceptionContext(isolate);
  return data;
}

// static
PerIsolateData* PerIsolateData::From(v8::Isolate* isolate) {
  auto* const data = static_cast<PerIsolateData*>(isolate->GetData(kDataSlot));
  CHECK(data);
  return data;
}

// static
const RuntimeFeatureSet* PerIsolateData::FeaturesOf(v8::Isolate* isolate) {
  auto* const data = static_cast<PerIsolateData*>(isolate->GetData(kDataSlot));
  return data ? &data->features_ : nullptr;
}

PerIsolateData::PerIsolateData(v8::Isolate* isolate, RuntimeFeatureSet features)
    : isolate_(isolate), features_(std::move(features)) {
  isolate_->AddMicrotasksCompletedCallback(
      &PerIsolateData::RunEndOfMicrotaskCheckpointTasks, this);
}

PerIsolateData::~PerIsolateData() {
  isolate_->RemoveMicrotasksCompletedCallback(
      &PerIsolateData::RunEndOfMicrotaskCheckpointTasks, this);
  isolate_->SetData(kDataSlot, nullptr);
}

bool PerIsolateData::secure_context() const {
  return IsSecureContext(isolate_->GetCurrentContext());
}

bool PerIsolateData::is_window() const {
  return window_ && !IsWorklet(isolate_->GetCurrentContext());
}

bool PerIsolateData::cross_origin_isolated() const {
  return IsCrossOriginIsolated(isolate_->GetCurrentContext());
}

v8::Local<v8::FunctionTemplate> PerIsolateData::InterfaceTemplate(
    v8::Isolate* isolate,
    const WrapperTypeInfo* info) {
  CHECK(info->kind != WrapperTypeInfo::Kind::kNamespace);
  const auto found = templates_.find(info);
  if (found != templates_.end()) {
    return found->second.Get(isolate).As<v8::FunctionTemplate>();
  }
  const v8::Local<v8::FunctionTemplate> interface_template =
      v8::FunctionTemplate::New(isolate);
  // Kept before the members go in, so that an interface whose members name it,
  // such as a method that takes one of its own objects, finds it.
  templates_.emplace(info,
                     v8::Eternal<v8::Template>(isolate, interface_template));
  info->install_interface_template(isolate, interface_template, *info);
  return interface_template;
}

v8::Local<v8::ObjectTemplate> PerIsolateData::HolderTemplate(
    v8::Isolate* isolate) {
  if (holder_template_.IsEmpty()) {
    // The instances of a function template's, which are API objects that V8
    // can wrap a C++ object in, as a plain object template's are not.
    holder_template_.Set(
        isolate, v8::FunctionTemplate::New(isolate)->InstanceTemplate());
  }
  return holder_template_.Get(isolate);
}

v8::Local<v8::ObjectTemplate> PerIsolateData::NamespaceTemplate(
    v8::Isolate* isolate,
    const WrapperTypeInfo* info) {
  CHECK(info->kind == WrapperTypeInfo::Kind::kNamespace);
  const auto found = templates_.find(info);
  if (found != templates_.end()) {
    return found->second.Get(isolate).As<v8::ObjectTemplate>();
  }
  const v8::Local<v8::ObjectTemplate> namespace_template =
      v8::ObjectTemplate::New(isolate);
  templates_.emplace(info,
                     v8::Eternal<v8::Template>(isolate, namespace_template));
  info->install_interface_template(isolate, namespace_template, *info);
  return namespace_template;
}

v8::Local<v8::FunctionTemplate> PerIsolateData::FindCrossOriginFunctionTemplate(
    v8::Isolate* isolate,
    const void* key) const {
  const auto found = cross_origin_function_templates_.find(key);
  if (found == cross_origin_function_templates_.end()) {
    return v8::Local<v8::FunctionTemplate>();
  }
  return found->second.Get(isolate);
}

void PerIsolateData::AddCrossOriginFunctionTemplate(
    v8::Isolate* isolate,
    const void* key,
    v8::Local<v8::FunctionTemplate> function_template) {
  cross_origin_function_templates_.emplace(
      key, v8::Eternal<v8::FunctionTemplate>(isolate, function_template));
}

v8::Local<v8::FunctionTemplate> PerIsolateData::FactoryFunctionTemplate(
    v8::Isolate* isolate,
    const ExposedConstructInfo& construct) {
  const auto found = factory_function_templates_.find(&construct);
  if (found != factory_function_templates_.end()) {
    return found->second.Get(isolate);
  }
  const v8::Local<v8::FunctionTemplate> function_template =
      v8::FunctionTemplate::New(
          isolate,
          construct.callback ? construct.callback : &KnownGapFactoryFunction,
          v8::External::New(isolate,
                            const_cast<ExposedConstructInfo*>(&construct),
                            kExposedConstructInfoTag),
          v8::Local<v8::Signature>(), construct.length,
          v8::ConstructorBehavior::kAllow, v8::SideEffectType::kHasSideEffect);
  function_template->Inherit(InterfaceTemplate(isolate, construct.target));
  function_template->SetClassName(ToV8StringFromUtf8(isolate, construct.name));
  function_template->SetExceptionContext(v8::ExceptionContext::kConstructor);
  factory_function_templates_.emplace(
      &construct,
      v8::Eternal<v8::FunctionTemplate>(isolate, function_template));
  return function_template;
}

bool PerIsolateData::FirstReachOfKnownGap(uint16_t number) {
  if (reported_known_gaps_.size() <= number) {
    reported_known_gaps_.resize(number + 1u);
  }
  if (reported_known_gaps_[number]) {
    return false;
  }
  reported_known_gaps_[number] = true;
  return true;
}

void PerIsolateData::ReportKnownGap(uint16_t number, std::string_view name) {
  if (FirstReachOfKnownGap(number) && known_gap_reporter_) {
    known_gap_reporter_.Run(name);
  }
}

void PerIsolateData::ReportKnownGapOfBehaviour(std::string_view name) {
  if (reported_behaviour_gaps_.emplace(name).second && known_gap_reporter_) {
    known_gap_reporter_.Run(name);
  }
}

v8::Local<v8::Private> PerIsolateData::KnownGapPrivate(v8::Isolate* isolate,
                                                       uint16_t number) {
  if (known_gap_privates_.size() <= number) {
    known_gap_privates_.resize(number + 1u);
  }
  v8::Eternal<v8::Private>& eternal = known_gap_privates_[number];
  if (eternal.IsEmpty()) {
    eternal.Set(isolate, v8::Private::New(isolate));
  }
  return eternal.Get(isolate);
}

void PerIsolateData::EnqueueEndOfMicrotaskCheckpointTask(
    base::OnceClosure task) {
  end_of_microtask_checkpoint_tasks_.push_back(std::move(task));
}

// static
void PerIsolateData::RunEndOfMicrotaskCheckpointTasks(v8::Isolate* isolate,
                                                      void* data) {
  // Those queued while these run wait for the next checkpoint.
  std::vector<base::OnceClosure> tasks;
  tasks.swap(
      static_cast<PerIsolateData*>(data)->end_of_microtask_checkpoint_tasks_);
  for (base::OnceClosure& task : tasks) {
    std::move(task).Run();
  }
}

void PerIsolateData::PushDictionaryContext(std::string_view dictionary_name) {
  dictionary_contexts_.push_back({std::string(dictionary_name), std::string()});
}

void PerIsolateData::SetDictionaryPropertyName(std::string_view property_name) {
  CHECK(!dictionary_contexts_.empty());
  dictionary_contexts_.back().property_name = property_name;
}

void PerIsolateData::PopDictionaryContext() {
  CHECK(!dictionary_contexts_.empty());
  dictionary_contexts_.pop_back();
}

std::vector<PerIsolateData::DictionaryContext>
PerIsolateData::dictionary_contexts_innermost_first() const {
  return {dictionary_contexts_.rbegin(), dictionary_contexts_.rend()};
}

bool PerIsolateData::HasInstance(v8::Isolate* isolate,
                                 const WrapperTypeInfo& info,
                                 v8::Local<v8::Value> value) const {
  const auto found = templates_.find(&info);
  return found != templates_.end() &&
         info.kind != WrapperTypeInfo::Kind::kNamespace &&
         found->second.Get(isolate).As<v8::FunctionTemplate>()->HasInstance(
             value);
}

v8::Local<v8::Context> PerIsolateData::EnsureScriptRegexpContext() {
  if (script_regexp_context_.IsEmpty()) {
    const v8::Local<v8::Context> context = v8::Context::New(isolate_);
    script_regexp_context_.Reset(isolate_, context);
  }
  return script_regexp_context_.Get(isolate_);
}

}  // namespace mitto::bindings
