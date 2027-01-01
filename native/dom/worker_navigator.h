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
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The HTML Standard's WorkerNavigator, a worker's `navigator`: what its
// creator's navigator says of the browser and the machine, from the Session's
// Persona and Machine, as Blink's NavigatorBase gives a worker the values of
// its creator's process, and the worker's own Web Locks; its other members are
// Known Gaps.
//
// Upstream: third_party/blink/renderer/core/workers/worker_navigator.h
// Upstream: third_party/blink/renderer/core/execution_context/navigator_base.cc

#ifndef MITTO_DOM_WORKER_NAVIGATOR_H_
#define MITTO_DOM_WORKER_NAVIGATOR_H_

#include <stdint.h>

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"

namespace mitto {

class LockManager;
class MediaCapabilities;
class Navigator;
class NavigatorUAData;
class NetworkInformation;
class Permissions;
class StorageBucketManager;
class StorageManager;

class WorkerNavigator final : public bindings::ScriptWrappable {
 public:
  // What `start` says of the browser and the machine, with `connection` for
  // the worker.
  static WorkerNavigator* Create(const PageStart& start,
                                 const PageConnection& connection);

  WorkerNavigator(const PageStart& start, const PageConnection& connection);
  ~WorkerNavigator() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface, which give what a window's navigator does.
  uint64_t HardwareConcurrency() const;
  std::u16string AppCodeName() const;
  std::u16string AppName() const;
  std::u16string AppVersion() const;
  std::u16string Platform() const;
  std::u16string Product() const;
  std::u16string UserAgent() const;
  std::u16string Language() const;
  v8::Local<v8::Value> Languages();
  bool OnLine() const;
  NetworkInformation* Connection();
  float DeviceMemory() const;
  NavigatorUAData* UserAgentData() const;
  mitto::Permissions* Permissions();
  mitto::MediaCapabilities* MediaCapabilities();
  StorageManager* Storage();
  mitto::LockManager* Locks();
  StorageBucketManager* StorageBuckets();
  bool GlobalPrivacyControl() const;

 private:
  // A window's navigator of the same values, which no page reaches, as Blink
  // shares NavigatorBase between both.
  const cppgc::Member<Navigator> navigator_;
  cppgc::Member<mitto::LockManager> locks_;
};

}  // namespace mitto

#endif  // MITTO_DOM_WORKER_NAVIGATOR_H_
