// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The bytes of a CryptoKey in a structured clone, which IndexedDB stores too:
// Blink's, so that they are the ones that Chrome writes for the same key.
//
// Upstream: third_party/blink/renderer/bindings/modules/v8/serialization/web_crypto_sub_tags.h
// Upstream: third_party/blink/renderer/bindings/modules/v8/serialization/v8_script_value_serializer_for_modules.cc
// Upstream: third_party/blink/renderer/bindings/modules/v8/serialization/v8_script_value_deserializer_for_modules.cc

#ifndef MITTO_DOM_CRYPTO_KEY_SERIALIZATION_H_
#define MITTO_DOM_CRYPTO_KEY_SERIALIZATION_H_

#include <optional>

#include "mitto/webcrypto/web_crypto_key.h"
#include "v8/include/v8-value-serializer.h"

namespace mitto {

// Writes `key` after its tag, or returns false for one that cannot be cloned.
bool WriteCryptoKey(v8::ValueSerializer& serializer,
                    const webcrypto::WebCryptoKey& key);

// Reads what WriteCryptoKey() wrote, or returns nullopt for bytes that hold no
// key. They may be anything: a stored value comes from the disk, and a message
// from another process.
std::optional<webcrypto::WebCryptoKey> ReadCryptoKey(
    v8::ValueDeserializer& deserializer);

}  // namespace mitto

#endif  // MITTO_DOM_CRYPTO_KEY_SERIALIZATION_H_
