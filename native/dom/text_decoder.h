// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The Encoding Standard's TextDecoder, as Blink's: any encoding that the
// registry has a label for but replacement, with Chrome's errors, a byte order
// mark of UTF-8 or UTF-16 dropped unless `ignoreBOM`, and `stream`, which
// keeps a sequence that the input cuts off for the next call.
//
// Upstream: third_party/blink/renderer/modules/encoding/text_decoder.h
// Upstream: third_party/blink/renderer/modules/encoding/text_decoder.cc
// Upstream: third_party/blink/renderer/modules/encoding/encoding.cc

#ifndef MITTO_DOM_TEXT_DECODER_H_
#define MITTO_DOM_TEXT_DECODER_H_

#include <stdint.h>

#include <memory>
#include <optional>
#include <string>

#include "base/containers/span.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/encoding/text_codec.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class TextDecoder final : public bindings::ScriptWrappable {
 public:
  static TextDecoder* Create(const std::u16string& label,
                             const bindings::TextDecoderOptions& options,
                             bindings::ExceptionState& exception_state);

  // `encoding` is the canonical name of the encoding.
  TextDecoder(std::string encoding, bool fatal, bool ignore_bom);
  ~TextDecoder() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface.
  std::u16string Encoding() const;
  bool Fatal() const { return fatal_; }
  bool IgnoreBOM() const { return ignore_bom_; }
  std::u16string Decode(std::optional<base::span<const uint8_t>> input,
                        const bindings::TextDecodeOptions& options,
                        bindings::ExceptionState& exception_state);

 private:
  const std::string encoding_;
  const bool fatal_;
  const bool ignore_bom_;
  // Whether the stream's first characters have gone by, so that a byte order
  // mark is no longer one.
  bool bom_seen_ = false;
  // Whether the last call had `stream`, so that this one goes on with its
  // stream.
  bool do_not_flush_ = false;
  // The decoder of the stream, kept after a stream ends for the next.
  std::unique_ptr<TextCodec> codec_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_DECODER_H_
