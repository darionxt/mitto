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
// The hash below is rapidhash, Copyright 2024 Nicolas De Carli, under the BSD
// 2-Clause license in third_party/rapidhash/LICENSE of Chromium's source tree.
// The readers follow third_party/blink/renderer/platform/wtf, under the license
// in that directory.
//
// Upstream: third_party/rapidhash/rapidhash.h
// Upstream: third_party/blink/renderer/platform/wtf/text/string_hasher.h
// Upstream: third_party/blink/renderer/platform/wtf/text/case_folding_hash.h
// Upstream: third_party/blink/renderer/platform/wtf/text/string_statics.cc

#include "mitto/string_hasher.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/numerics/byte_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/string_view_util.h"

namespace mitto {
namespace {

constexpr uint64_t kRapidSeed = 0xbdd89aa982704029ull;
constexpr uint64_t kRapidSecret[3] = {
    0x2d358dccaa6c78a5ull, 0x8bb84b93962eacc9ull, 0x4b33a62ed433d4a3ull};

// Upstream readers take a pointer into the input. These take the input and an
// offset into it, in characters, which are its bytes here.

// PlainHashReader, which reads the bytes as they are.
struct PlainHashReader {
  static constexpr size_t kCompressionFactor = 1;
  static constexpr size_t kExpansionFactor = 1;

  static uint64_t Read64(std::string_view data, size_t index) {
    return base::U64FromLittleEndian(
        base::as_byte_span(data).subspan(index).first<8u>());
  }

  static uint64_t Read32(std::string_view data, size_t index) {
    return base::U32FromLittleEndian(
        base::as_byte_span(data).subspan(index).first<4u>());
  }

  static uint64_t ReadSmall(std::string_view data, size_t k) {
    return (uint64_t{Byte(data, 0)} << 56) |
           (uint64_t{Byte(data, k >> 1)} << 32) | Byte(data, k - 1);
  }

 private:
  static uint8_t Byte(std::string_view data, size_t index) {
    return static_cast<uint8_t>(data[index]);
  }
};

// CaseFoldingHashReader<LChar>, which gives two bytes for each character.
struct CaseFoldingHashReader {
  static constexpr size_t kCompressionFactor = 1;
  static constexpr size_t kExpansionFactor = 2;

  static uint64_t Read64(std::string_view data, size_t index) {
    return Read32(data, index) | (Read32(data, index + 2) << 32);
  }

  static uint64_t Read32(std::string_view data, size_t index) {
    return FoldCase(data[index]) | (FoldCase(data[index + 1]) << 16);
  }

  static uint64_t ReadSmall(std::string_view data, size_t k) {
    DCHECK_EQ(k, 2u);
    return FoldCase(data[0]);
  }

 private:
  // Upstream folds Latin-1 by a table, which agrees with this for ASCII.
  static uint64_t FoldCase(char character) {
    return static_cast<uint8_t>(base::ToLowerASCII(character));
  }
};

std::pair<uint64_t, uint64_t> RapidMul128(uint64_t a, uint64_t b) {
  const unsigned __int128 product = static_cast<unsigned __int128>(a) * b;
  return {static_cast<uint64_t>(product), static_cast<uint64_t>(product >> 64)};
}

uint64_t RapidMix(uint64_t a, uint64_t b) {
  const auto [low, high] = RapidMul128(a, b);
  return low ^ high;
}

// rapidhash_internal(), where `len` is the number of bytes that the reader
// gives.
template <class Reader>
uint64_t RapidHashInternal(std::string_view data,
                           const size_t len,
                           uint64_t seed,
                           const uint64_t (&secret)[3]) {
  constexpr size_t x = Reader::kCompressionFactor;
  constexpr size_t y = Reader::kExpansionFactor;
  DCHECK_EQ(len % y, 0u);

  size_t p = 0;
  seed ^= RapidMix(seed ^ secret[0], secret[1]) ^ len;
  uint64_t a;
  uint64_t b;
  if (len <= 16) {
    if (len >= 4) {
      const size_t plast = p + (len - 4) * x / y;
      a = (Reader::Read32(data, p) << 32) | Reader::Read32(data, plast);
      const size_t delta = ((len & 24) >> (len >> 3)) * x / y;
      b = (Reader::Read32(data, p + delta) << 32) |
          Reader::Read32(data, plast - delta);
    } else if (len > 0) {
      a = Reader::ReadSmall(data, len);
      b = 0;
    } else {
      a = b = 0;
    }
  } else {
    size_t i = len;
    if (i > 48) {
      uint64_t see1 = seed;
      uint64_t see2 = seed;
      do {
        seed = RapidMix(Reader::Read64(data, p) ^ secret[0],
                        Reader::Read64(data, p + 8 * x / y) ^ seed);
        see1 = RapidMix(Reader::Read64(data, p + 16 * x / y) ^ secret[1],
                        Reader::Read64(data, p + 24 * x / y) ^ see1);
        see2 = RapidMix(Reader::Read64(data, p + 32 * x / y) ^ secret[2],
                        Reader::Read64(data, p + 40 * x / y) ^ see2);
        p += 48 * x / y;
        i -= 48;
      } while (i >= 48);
      seed ^= see1 ^ see2;
    }
    if (i > 16) {
      seed = RapidMix(Reader::Read64(data, p) ^ secret[2],
                      Reader::Read64(data, p + 8 * x / y) ^ seed ^ secret[1]);
      if (i > 32) {
        seed = RapidMix(Reader::Read64(data, p + 16 * x / y) ^ secret[2],
                        Reader::Read64(data, p + 24 * x / y) ^ seed);
      }
    }
    // Upstream reads from the end of what is left, which can go back over what
    // the loop above has read, so the offset from `p` can be below 0.
    const auto from_end = [p, i](ptrdiff_t back) {
      return static_cast<size_t>(static_cast<ptrdiff_t>(p) +
                                 (static_cast<ptrdiff_t>(i) - back) *
                                     static_cast<ptrdiff_t>(x) /
                                     static_cast<ptrdiff_t>(y));
    };
    a = Reader::Read64(data, from_end(16));
    b = Reader::Read64(data, from_end(8));
  }
  a ^= secret[1];
  b ^= seed;
  std::tie(a, b) = RapidMul128(a, b);
  return RapidMix(a ^ secret[0] ^ len, b ^ secret[1]);
}

// internal::MaskTop8Bits(), which leaves 8 bits for StringImpl's flags and
// never gives 0, which stands for a hash not worked out yet.
uint32_t MaskTop8Bits(uint64_t result) {
  constexpr uint32_t kFlagCount = 8;
  result &= (1u << (32 - kFlagCount)) - 1;
  if (!result) {
    result = 0x80000000u >> kFlagCount;
  }
  return static_cast<uint32_t>(result);
}

template <class Reader>
uint32_t HashString24WithReader(std::string_view data) {
  return MaskTop8Bits(RapidHashInternal<Reader>(
      data, data.size() * Reader::kExpansionFactor / Reader::kCompressionFactor,
      kRapidSeed, kRapidSecret));
}

}  // namespace

uint32_t HashString24(std::string_view data) {
  return HashString24WithReader<PlainHashReader>(data);
}

uint32_t CaseFoldingHashString24(std::string_view name) {
  return HashString24WithReader<CaseFoldingHashReader>(name);
}

uint32_t HashWideString24(std::u16string_view data) {
  // ConvertTo8BitHashReader gives what PlainHashReader gives the 8-bit form.
  if (std::ranges::all_of(data, [](char16_t c) { return c <= 0xFF; })) {
    std::string latin1(data.size(), '\0');
    std::ranges::transform(data, latin1.begin(),
                           [](char16_t c) { return static_cast<char>(c); });
    return HashString24(latin1);
  }
  return HashString24(base::as_string_view(base::as_byte_span(data)));
}

uint64_t RapidHash(base::span<const uint8_t> data) {
  return RapidHashInternal<PlainHashReader>(
      base::as_string_view(data), data.size(), kRapidSeed, kRapidSecret);
}

}  // namespace mitto
