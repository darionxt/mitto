// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Encrypted Media Extensions' MediaKeySystemAccess: what decodingInfo() gives
// beside its answer for a configuration with a key system that the browser has.
// Of those a Page has ClearKey alone. createMediaKeys() is a Known Gap.
//
// Upstream: third_party/blink/renderer/modules/encryptedmedia/media_key_system_access.cc

#ifndef MITTO_DOM_MEDIA_KEY_SYSTEM_ACCESS_H_
#define MITTO_DOM_MEDIA_KEY_SYSTEM_ACCESS_H_

#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/media/clear_key.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

class MediaKeySystemAccess final : public bindings::ScriptWrappable {
 public:
  static MediaKeySystemAccess* Create(
      std::u16string key_system,
      media::KeySystemConfiguration configuration);
  // The one a Known Gap gives, whose wrapper is of `info`.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  MediaKeySystemAccess();
  MediaKeySystemAccess(std::u16string key_system,
                       media::KeySystemConfiguration configuration);
  ~MediaKeySystemAccess() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string KeySystem() const { return key_system_; }
  v8::Local<v8::Object> GetConfiguration() const;

 private:
  const std::u16string key_system_;
  const media::KeySystemConfiguration configuration_;
};

}  // namespace mitto

#endif  // MITTO_DOM_MEDIA_KEY_SYSTEM_ACCESS_H_
