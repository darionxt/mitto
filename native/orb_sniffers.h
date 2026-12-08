// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The sniffers that Opaque Response Blocking reads a response's first bytes
// with, as Chrome's network service does.
//
// Upstream: services/network/public/cpp/orb/orb_sniffers.h

#ifndef MITTO_ORB_SNIFFERS_H_
#define MITTO_ORB_SNIFFERS_H_

#include <string_view>

namespace mitto::network::orb {

// Three conclusions are possible from sniffing a byte sequence:
//  - No: meaning that the data definitively doesn't match the indicated type.
//  - Yes: meaning that the data definitive does match the indicated type.
//  - Maybe: meaning that if more bytes are appended to the stream, it's
//    possible to get a Yes result. For example, if we are sniffing for a tag
//    like "<html", a kMaybe result would occur if the data contains just
//    "<ht".
enum SniffingResult {
  kNo,
  kMaybe,
  kYes,
};

SniffingResult SniffForHTML(std::string_view data);
SniffingResult SniffForXML(std::string_view data);
SniffingResult SniffForJSON(std::string_view data);

// Sniff for patterns that indicate |data| only ought to be consumed by XHR()
// or fetch(). This detects Javascript parser-breaker and particular JS
// infinite-loop patterns, which are used conventionally as a defense against
// JSON data exfiltration by means of a <script> tag.
SniffingResult SniffForFetchOnlyResource(std::string_view data);

}  // namespace mitto::network::orb

#endif  // MITTO_ORB_SNIFFERS_H_
