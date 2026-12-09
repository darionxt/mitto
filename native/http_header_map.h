// Copyright (C) 2006 Apple Computer, Inc.  All rights reserved.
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
//
// The order in which Blink hands a subresource's headers to the network
// service.
//
// Blink holds them in an HTTPHeaderMap, which is a WTF::HashMap, and goes
// through it from the first bucket to the last. So where a header goes depends
// on its name, and on how many others there are, because the table grows with
// them. The source export leaves Blink out, so this is ported from
// third_party/blink/renderer/platform/network/http_header_map.h and
// .../wtf/hash_table.h, with the hash of a name in string_hasher.h.
//
// Upstream: third_party/blink/renderer/platform/network/http_header_map.h
// Upstream: third_party/blink/renderer/platform/wtf/hash_table.h

#ifndef MITTO_HTTP_HEADER_MAP_H_
#define MITTO_HTTP_HEADER_MAP_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/containers/span.h"

namespace mitto {

// Returns `names`, which are valid header names and differ even in another
// case, in the order that a map gives them after they were added in this order.
// That order only counts where two names land in the same bucket.
std::vector<std::string> HTTPHeaderMapOrder(
    base::span<const std::string_view> names);

}  // namespace mitto

#endif  // MITTO_HTTP_HEADER_MAP_H_
