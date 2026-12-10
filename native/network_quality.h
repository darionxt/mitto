// Copyright 2019 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// Ported from the parts of Chromium that add noise for each host to the network
// quality estimate in the rtt and downlink client hints, with the upstream
// names kept: content/browser/client_hints/client_hints.cc, where the browser
// process works them out for a navigation, and
// third_party/blink/renderer/platform/network/network_state_notifier.cc, where
// the renderer process of a page works them out for a subresource. The source
// export leaves both out.
//
// Upstream: content/browser/client_hints/client_hints.cc
// Upstream: third_party/blink/renderer/platform/network/network_state_notifier.cc
// Upstream: third_party/blink/renderer/platform/network/network_state_notifier.h
// Upstream: third_party/blink/renderer/core/loader/frame_fetch_context.cc
// Upstream: third_party/blink/renderer/modules/netinfo/network_information.cc

#ifndef MITTO_NETWORK_QUALITY_H_
#define MITTO_NETWORK_QUALITY_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "base/time/time.h"

class GURL;

namespace net {
class SchemefulSite;
}  // namespace net

namespace mitto {

// What Chrome's network quality estimator has, which
// network::NetworkQualityTracker hands to the browser process and to each
// renderer process alike, and the salts that one run of Chrome adds noise with.
struct NetworkQuality {
  NetworkQuality();
  NetworkQuality(const NetworkQuality&);
  NetworkQuality& operator=(const NetworkQuality&);
  ~NetworkQuality();

  base::TimeDelta http_rtt;
  int32_t downstream_throughput_kbps = 0;

  // RandomizationSalt() of the browser process, from 1 to 21.
  uint8_t browser_salt = 1;

  // What the salt of the renderer process of each site comes from. Chrome
  // draws one from 1 to 20 when it starts a renderer process, and a Session
  // stands for one renderer process for each site of a page.
  std::string renderer_salt_key;
};

// The salt of the renderer process of the pages of `site`: 1 plus the first 8
// bytes of the SHA-256 of `renderer_salt_key`, a space and the serialized site,
// as a big-endian number, modulo 20.
uint8_t RendererSalt(const NetworkQuality& quality,
                     const net::SchemefulSite& site);

// Whether `name`, in any case, is rtt or downlink, which these work out.
bool IsNetworkQualityHint(std::string_view name);

// The value of the hint `name`, rtt or downlink, on a navigation's hop to
// `url`: what AddRttHeader() and AddDownlinkHeader() write in the browser
// process.
std::string GetNavigationNetworkQualityHint(const NetworkQuality& quality,
                                            std::string_view name,
                                            const GURL& url);

// What the renderer process of the pages of `page_site` gives for the host of
// `url`: NetworkStateNotifier::RoundRtt() and RoundMbps(), which a page of that
// host reads in navigator.connection, and a subresource to it sends in its
// hints.
struct RendererNetworkQuality {
  // In milliseconds.
  uint32_t rtt = 0;
  // In Mbps.
  double downlink = 0;
};
RendererNetworkQuality GetRendererNetworkQuality(
    const NetworkQuality& quality,
    const net::SchemefulSite& page_site,
    const GURL& url);

// The value of the hint `name`, rtt or downlink, on a subresource that starts
// at `url` from a page of `page_site`: what
// FrameFetchContext::AddClientHintsIfNecessary() writes in the renderer process
// of that site.
std::string GetSubresourceNetworkQualityHint(
    const NetworkQuality& quality,
    std::string_view name,
    const net::SchemefulSite& page_site,
    const GURL& url);

}  // namespace mitto

#endif  // MITTO_NETWORK_QUALITY_H_
