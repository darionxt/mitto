// Copyright (C) 2005, 2006, 2008, 2010, 2013 Apple Inc. All rights reserved.
// Copyright (C) 2010 Patrick Gansterer <paroga@paroga.com>
// Copyright (C) 2006, 2007, 2008, 2012, 2013 Apple Inc. All rights reserved
// Copyright (C) Research In Motion Limited 2009. All rights reserved.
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
//
// rapidhash - Very fast, high quality, platform-independent hashing algorithm.
// Copyright (C) 2024 Nicolas De Carli
//
// Based on 'wyhash', by Wang Yi <godspeed_china@yeah.net>
//
// BSD 2-Clause License (https://www.opensource.org/licenses/bsd-license.php)
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//    * Redistributions of source code must retain the above copyright
//      notice, this list of conditions and the following disclaimer.
//    * Redistributions in binary form must reproduce the above
//      copyright notice, this list of conditions and the following disclaimer
//      in the documentation and/or other materials provided with the
//      distribution.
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
// Copyright (C) 2010 Apple Inc. All Rights Reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Blink's hash of a string, which its hash tables and StringImpl::GetHash()
// use. The source export leaves Blink out, so this is ported from
// third_party/blink/renderer/platform/wtf/text/string_hasher.h,
// .../wtf/text/case_folding_hash.h and third_party/rapidhash/rapidhash.h.
//
// Upstream: third_party/blink/renderer/platform/wtf/text/string_hasher.h
// Upstream: third_party/blink/renderer/platform/wtf/text/case_folding_hash.h
// Upstream: third_party/blink/renderer/platform/wtf/text/string_statics.cc
// Upstream: third_party/rapidhash/rapidhash.h

#ifndef MITTO_STRING_HASHER_H_
#define MITTO_STRING_HASHER_H_

#include <stdint.h>

#include <string_view>

#include "base/containers/span.h"

namespace mitto {

// HashString24() with PlainHashReader: what StringImpl::GetHash() gives a
// string of 8-bit characters, such as the host of a URL.
uint32_t HashString24(std::string_view data);

// HashString24() with CaseFoldingHashReader<LChar>: what
// DeprecatedCaseFoldingHash gives a header name. It reads each character as a
// UTF-16 code unit after case folding, which a header name only needs for
// ASCII.
uint32_t CaseFoldingHashString24(std::string_view name);

// HashWideString24(): what StringImpl::GetHash() gives a string of UTF-16 code
// units, such as an attribute's name. One of Latin-1 characters hashes as its
// 8-bit form does, and any other as the bytes of its UTF-16.
uint32_t HashWideString24(std::u16string_view data);

// rapidhash(), whose lower half is Blink's hash of keys that are plain numbers.
uint64_t RapidHash(base::span<const uint8_t> data);

}  // namespace mitto

#endif  // MITTO_STRING_HASHER_H_
