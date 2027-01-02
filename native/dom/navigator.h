// Copyright (C) 2000 Harri Porten (porten@kde.org)
// Copyright (c) 2000 Daniel Molkentin (molkentin@kde.org)
// Copyright (c) 2000 Stefan Schimanski (schimmi@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006 Apple Computer, Inc.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston,
// MA 02110-1301, USA
//
// Copyright (C) 2008 Apple Inc. All Rights Reserved.
// Copyright (C) 2013 Samsung Electronics. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011, Google Inc. All rights reserved.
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
// The HTML Standard's Navigator, a window's `navigator`, with what the
// Session's Persona says of the browser, its user agent, client hints and
// languages, and what its Machine says of the computer: processors, memory and
// touch points, and the PDF viewer's plugins, and sendBeacon(). Its other
// members are Known Gaps.
//
// Upstream: third_party/blink/renderer/core/frame/navigator.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_id.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_language.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_device_memory.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_concurrent_hardware.cc
// Upstream: third_party/blink/renderer/core/frame/navigator_ua.cc
// Upstream: third_party/blink/renderer/core/execution_context/navigator_base.cc
// Upstream: third_party/blink/renderer/modules/plugins/navigator_plugins.cc
// Upstream: third_party/blink/renderer/modules/gamepad/navigator_gamepad.cc
// Upstream: device/gamepad/public/cpp/gamepads.h
// Upstream: third_party/blink/renderer/modules/beacon/navigator_beacon.cc
// Upstream: third_party/blink/renderer/core/loader/ping_loader.cc
// Upstream: third_party/blink/renderer/core/loader/beacon_data.cc

#ifndef MITTO_DOM_NAVIGATOR_H_
#define MITTO_DOM_NAVIGATOR_H_

#include <stddef.h>
#include <stdint.h>

#include <optional>
#include <string>
#include <vector>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/page_messages.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-container.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-promise.h"
#include "v8/include/v8-traced-handle.h"

namespace mitto {

class CredentialsContainer;
class Geolocation;
class Keyboard;
class MediaCapabilities;
class MediaDevices;
class MimeTypeArray;
class LockManager;
class NavigatorUAData;
class NetworkInformation;
class Permissions;
class PluginArray;
class Scheduling;
class StorageBucketManager;
class StorageManager;
class UserActivation;
class Window;
class XRSystem;

class Navigator final : public bindings::ScriptWrappable {
 public:
  // What `start` says of the browser and the machine, with `connection` for
  // the window's document, of `window`, or of none behind a worker's.
  static Navigator* Create(const PageStart& start,
                           const PageConnection& connection,
                           Window* window);

  Navigator(const PageStart& start,
            const PageConnection& connection,
            Window* window);
  ~Navigator() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  uint64_t HardwareConcurrency() const;
  bool CookieEnabled() const;
  std::u16string AppCodeName() const;
  std::u16string AppName() const;
  std::u16string AppVersion() const;
  std::u16string Platform() const;
  std::u16string Product() const;
  std::u16string ProductSub() const;
  std::u16string UserAgent() const;
  std::u16string Vendor() const;
  std::u16string VendorSub() const;
  std::u16string Language() const;
  // The same frozen array each time, as [CachedAttribute] keeps it.
  v8::Local<v8::Value> Languages();
  const std::vector<std::u16string>& LanguageList() const { return languages_; }
  bool OnLine() const;
  bool Webdriver() const;
  bool PdfViewerEnabled() const;
  // The same object each time, [SameObject], made the first time a page asks,
  // as NavigatorPlugins keeps them.
  PluginArray* Plugins();
  MimeTypeArray* MimeTypes();
  bool JavaEnabled() const;
  NetworkInformation* Connection();
  float DeviceMemory() const;
  // A new object each time, as Blink makes one.
  NavigatorUAData* UserAgentData() const;
  // The window's Web Locks, made the first time.
  mitto::LockManager* Locks();
  mitto::LockManager* GetLocksIfExists() const { return locks_.Get(); }
  int32_t MaxTouchPoints() const;
  std::optional<std::u16string> DoNotTrack() const;
  bool GlobalPrivacyControl() const;
  // [SameObject], each made the first time a page asks.
  mitto::Permissions* Permissions();
  mitto::Geolocation* Geolocation();
  StorageManager* Storage();
  StorageBucketManager* StorageBuckets();
  // The Credential Management API's container, [SameObject], made the first
  // time a page asks.
  CredentialsContainer* Credentials();
  // [SameObject]: whether the user has activated the window, and what waits of
  // the user's input.
  mitto::UserActivation* UserActivation();
  mitto::Scheduling* Scheduling();
  // Whether the browser holds a WebAuthn request of the container's.
  bool HasPublicKeyRequest() const;
  // How many of navigator.geolocation's requests wait on a timer.
  size_t GeolocationTimerCount() const;
  // A new array each time, of kItemsLengthCap nulls: no gamepad is there. It
  // throws where the document's permissions policy withholds them.
  HeapValueVector<cppgc::Member<bindings::ScriptWrappable>> GetGamepads(
      bindings::ExceptionState& exception_state) const;
  // The same promise each time, which resolves from a task of its own with
  // the BatteryManager once the device service gives its first reading.
  v8::Local<v8::Promise> GetBattery();
  // [SameObject], made the first time a page asks.
  mitto::Keyboard* Keyboard();
  // [SameObject], of the Machine's media devices.
  mitto::MediaDevices* MediaDevices();
  // [SameObject], made the first time a page asks.
  mitto::MediaCapabilities* MediaCapabilities();
  // XRSystem::xr(): [SameObject], made the first time a page asks, and null
  // once the window's frame is gone.
  XRSystem* Xr();
  // NavigatorCPUPerformance: Chrome's tier of the processors, from their
  // number, as content::cpu_performance gives it for an AMD or Intel CPU of
  // none of the models it singles out.
  uint16_t CpuPerformance() const;
  // Sends `data` to `url` in a POST that outlives the document, as Blink's
  // NavigatorBeacon does, and returns whether it went: false for a detached
  // window, and for one past the keepalive quota of the document's requests.
  bool SendBeacon(
      const std::u16string& url,
      const std::optional<
          bindings::
              ReadableStreamOrBlobOrArrayBufferOrArrayBufferViewOrFormDataOrURLSearchParamsOrUSVString>&
          data,
      bindings::ExceptionState& exception_state);
  // NavigatorContentUtils: the navigator's window's checks of the scheme and
  // the URL, each refusal thrown as Chrome throws it
  // (navigator_content_utils.h). A call that passes asks Chrome's browser for
  // what the page never sees, so it does nothing more.
  void RegisterProtocolHandler(const std::u16string& scheme,
                               const std::u16string& url,
                               bindings::ExceptionState& exception_state);
  void UnregisterProtocolHandler(const std::u16string& scheme,
                                 const std::u16string& url,
                                 bindings::ExceptionState& exception_state);

 private:
  const cppgc::Member<Window> window_;
  const PageNavigator navigator_;
  // navigator.languages, from the languages of Chrome's setting, or the
  // Persona's locale for none.
  const std::vector<std::u16string> languages_;
  const int processors_;
  const int memory_;
  const int touch_points_;
  const PageConnection connection_values_;
  const PageMediaDevices media_devices_;
  const std::string effective_type_;
  v8::TracedReference<v8::Array> languages_array_;
  v8::TracedReference<v8::Promise> battery_promise_;
  cppgc::Member<NetworkInformation> connection_;
  cppgc::Member<PluginArray> plugins_;
  cppgc::Member<MimeTypeArray> mime_types_;
  cppgc::Member<mitto::Permissions> permissions_;
  cppgc::Member<mitto::Geolocation> geolocation_;
  cppgc::Member<StorageManager> storage_;
  cppgc::Member<StorageBucketManager> storage_buckets_;
  cppgc::Member<mitto::Keyboard> keyboard_;
  cppgc::Member<mitto::MediaDevices> media_devices_object_;
  cppgc::Member<mitto::MediaCapabilities> media_capabilities_;
  cppgc::Member<mitto::LockManager> locks_;
  cppgc::Member<CredentialsContainer> credentials_;
  cppgc::Member<mitto::UserActivation> user_activation_;
  cppgc::Member<mitto::Scheduling> scheduling_;
  cppgc::Member<XRSystem> xr_;
};

}  // namespace mitto

#endif  // MITTO_DOM_NAVIGATOR_H_
