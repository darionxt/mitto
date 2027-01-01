// Copyright (C) 2008 Apple Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2021 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/worker_navigator.h"

#include "mitto/bindings/v8_worker_navigator.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/lock_manager.h"
#include "mitto/dom/navigator.h"

namespace mitto {

// static
WorkerNavigator* WorkerNavigator::Create(const PageStart& start,
                                         const PageConnection& connection) {
  return bindings::MakeGarbageCollected<WorkerNavigator>(start, connection);
}

WorkerNavigator::WorkerNavigator(const PageStart& start,
                                 const PageConnection& connection)
    : navigator_(Navigator::Create(start, connection, nullptr)) {}

WorkerNavigator::~WorkerNavigator() = default;

const bindings::WrapperTypeInfo* WorkerNavigator::GetWrapperTypeInfo() const {
  return &bindings::V8WorkerNavigator::kWrapperTypeInfo;
}

void WorkerNavigator::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(navigator_);
  visitor->Trace(locks_);
}

uint64_t WorkerNavigator::HardwareConcurrency() const {
  return navigator_->HardwareConcurrency();
}

std::u16string WorkerNavigator::AppCodeName() const {
  return navigator_->AppCodeName();
}

std::u16string WorkerNavigator::AppName() const {
  return navigator_->AppName();
}

std::u16string WorkerNavigator::AppVersion() const {
  return navigator_->AppVersion();
}

std::u16string WorkerNavigator::Platform() const {
  return navigator_->Platform();
}

std::u16string WorkerNavigator::Product() const {
  return navigator_->Product();
}

std::u16string WorkerNavigator::UserAgent() const {
  return navigator_->UserAgent();
}

std::u16string WorkerNavigator::Language() const {
  return navigator_->Language();
}

v8::Local<v8::Value> WorkerNavigator::Languages() {
  return navigator_->Languages();
}

bool WorkerNavigator::OnLine() const {
  return navigator_->OnLine();
}

NetworkInformation* WorkerNavigator::Connection() {
  return navigator_->Connection();
}

float WorkerNavigator::DeviceMemory() const {
  return navigator_->DeviceMemory();
}

NavigatorUAData* WorkerNavigator::UserAgentData() const {
  return navigator_->UserAgentData();
}

mitto::Permissions* WorkerNavigator::Permissions() {
  return navigator_->Permissions();
}

mitto::MediaCapabilities* WorkerNavigator::MediaCapabilities() {
  return navigator_->MediaCapabilities();
}

StorageManager* WorkerNavigator::Storage() {
  return navigator_->Storage();
}

StorageBucketManager* WorkerNavigator::StorageBuckets() {
  return navigator_->StorageBuckets();
}

// A worker reads the setting from the preferences of its creator's renderer.
// Upstream: third_party/blink/renderer/modules/global_privacy_control/navigator_global_privacy_control.cc
bool WorkerNavigator::GlobalPrivacyControl() const {
  return navigator_->GlobalPrivacyControl();
}

// LockManager::locks(): the worker's own, made the first time.
mitto::LockManager* WorkerNavigator::Locks() {
  if (!locks_) {
    locks_ = bindings::MakeGarbageCollected<mitto::LockManager>(
        ExecutionContext::Current());
  }
  return locks_.Get();
}

}  // namespace mitto
