// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2001 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
// Copyright 2024 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/resource.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/check.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/resource_fetcher.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// What a request's network error would be named if the Page program, with no
// //net, could name it: a response of an error status that a resource does
// not ignore fails as ResourceError::HttpError(),
// net::ERR_HTTP_RESPONSE_CODE_FAILURE.
constexpr int kHttpResponseCodeFailure = -379;

// Resource::ShouldIgnoreHTTPStatusCodeErrors(): an image takes any status.
bool IgnoresHttpStatusErrors(ResourceType type) {
  // ImageResource's and RawResource's ShouldIgnoreHTTPStatusCodeErrors(), a
  // text track's too.
  return type == ResourceType::kImage || type == ResourceType::kRaw ||
         type == ResourceType::kTextTrack;
}

// Whether `feature` is on for the Page, or on, its setting for stable, with
// no isolate that has the bindings' data.
bool IsStableFeatureEnabled(bindings::RuntimeFeature feature) {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return !features || features->IsEnabled(feature);
}

// SVGDocumentResource's MimeTypeAllowed(), of the MIME type essence that the
// Content-Type line of the response names, in lower case.
bool IsSvgDocumentMimeType(const std::string& mime_type) {
  return mime_type == "image/svg+xml" || mime_type == "text/xml" ||
         mime_type == "application/xml" || mime_type == "application/xhtml+xml";
}

bool HasMetadata(const std::vector<IntegrityMetadata>& set,
                 const IntegrityMetadata& metadata) {
  return std::ranges::any_of(set, [&metadata](const IntegrityMetadata& item) {
    return item.algorithm == metadata.algorithm && item.value == metadata.value;
  });
}

bool SameMetadata(const std::vector<IntegrityMetadata>& a,
                  const std::vector<IntegrityMetadata>& b) {
  return std::ranges::all_of(a,
                             [&b](const IntegrityMetadata& item) {
                               return HasMetadata(b, item);
                             }) &&
         std::ranges::all_of(b, [&a](const IntegrityMetadata& item) {
           return HasMetadata(a, item);
         });
}

}  // namespace

bool IntegritySetsEqual(const IntegrityMetadataSet& a,
                        const IntegrityMetadataSet& b) {
  return SameMetadata(a.hashes, b.hashes) &&
         SameMetadata(a.public_keys, b.public_keys);
}

Resource::Resource(ResourceType type,
                   GURL url,
                   FetchMode mode,
                   FetchCredentialsMode credentials)
    : type_(type),
      url_(std::move(url)),
      mode_(mode),
      credentials_(credentials) {}

Resource::~Resource() = default;

void Resource::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(clients_);
  visitor->Trace(fetcher_);
}

void Resource::AddClient(ResourceClient* client) {
  clients_.push_back(client);
  // A client of a resource that has ended hears of it at once, as Blink's
  // ImageResourceContent::AddObserver() tells it.
  if (IsLoaded()) {
    client->NotifyFinished(*this);
  }
}

void Resource::RemoveClient(ResourceClient* client) {
  // One of a client added more than once, as Blink's counted set of clients
  // keeps one for each add.
  bool removed = false;
  clients_.EraseIf([client, &removed](ResourceClient* item) {
    if (removed || item != client) {
      return false;
    }
    removed = true;
    return true;
  });
  // An SVG document's resource has no clients in Blink, only the observers of
  // its content, which the page's SVGDocumentResourceTracker keeps, so nothing
  // cancels its load.
  if (removed && !HasClients() && IsLoading() && cancel_load_ &&
      type_ != ResourceType::kSVGDocument) {
    if (ResourceFetcher* const fetcher = fetcher_.Get()) {
      fetcher->ScheduleCancel(*this);
    }
  }
}

bool Resource::HasClients() const {
  return std::ranges::any_of(clients_.ToVector(),
                             [](ResourceClient* client) { return client; });
}

void Resource::Block() {
  blocked_ = true;
  Finish(kBlockedByClient);
}

void Resource::ResponseReceived(FetchResponseHead head, std::string mime_type) {
  response_ = std::move(head);
  mime_type_ = std::move(mime_type);
  for (ResourceClient* client : clients_.ToVector()) {
    if (client) {
      client->ResponseReceived(*this);
    }
  }
}

void Resource::AppendData(const std::string& bytes) {
  // PreloadHelper::StartPreload() fetches a text track with
  // kDoNotBufferData, and nothing in a Page reads one, so its body goes.
  if (type_ != ResourceType::kTextTrack) {
    body_ += bytes;
  }
  for (ResourceClient* client : clients_.ToVector()) {
    if (client) {
      client->DataReceived(*this);
    }
  }
}

void Resource::Finish(int net_error) {
  if (!IsLoading()) {
    return;
  }
  // ResourceLoader::DidReceiveResponse(): a status of 400 or more fails a
  // resource that does not ignore it.
  if (!net_error && response_.status >= 400 &&
      !IgnoresHttpStatusErrors(type_)) {
    net_error = kHttpResponseCodeFailure;
  }
  // Resource::CheckResourceIntegrity(), of Resource::Data(), which a fetch
  // or a track preload leaves empty, as PreloadHelper streams it, and a
  // prefetch, which Chrome's PrefetchURLLoader drains in the browser.
  if (!net_error) {
    passed_unencoded_digests_ = CheckUnencodedDigests(
        response_.unencoded_digests,
        type_ == ResourceType::kRaw || type_ == ResourceType::kTextTrack ||
                type_ == ResourceType::kLinkPrefetch
            ? std::string_view()
            : std::string_view(body_));
    // Then the metadata that the request captured, which a preload takes
    // only for a script, a sheet or a font, over the whole body.
    if (!passed_unencoded_digests_) {
      passed_integrity_checks_ = false;
      integrity_report_.push_back(
          UnencodedDigestMismatchMessage(ElidedUrl(url_)));
    } else if (!integrity_.empty()) {
      passed_integrity_checks_ = CheckSubresourceIntegrity(
          integrity_, body_, ElidedUrl(url_), !response_.opaque,
          response_.headers, integrity_report_);
    }
  } else {
    passed_integrity_checks_ = false;
  }
  if (net_error) {
    status_ = ResourceStatus::kLoadError;
    net_error_ = net_error;
    // Nothing reads what came of a load that failed.
    body_.clear();
    body_.shrink_to_fit();
  } else if (type_ == ResourceType::kImage && !passed_unencoded_digests_) {
    // ImageResource::IntegrityFailure(), as CSSResourceIntegrityEnforcement
    // has it: an image whose body does not match the digests that its
    // response's Unencoded-Digest line asserts fails as a load error, of
    // which the console hears nothing.
    status_ = ResourceStatus::kLoadError;
    body_.clear();
    body_.shrink_to_fit();
  } else if (type_ == ResourceType::kImage) {
    // An image fails as a decode error when no decoder reads its header.
    image_ = ReadImageHeader(body_, mime_type_);
    status_ = image_ ? ResourceStatus::kCached : ResourceStatus::kDecodeError;
    // The Page decodes no pixels, so nothing reads the body again.
    body_.clear();
    body_.shrink_to_fit();
  } else if (type_ == ResourceType::kSVGDocument) {
    // SVGDocumentResource::Finish(): with CSSResourceIntegrityEnforcement, an
    // SVG document whose body fails its checks fails as a load error, and
    // then, in UpdateContent(), as a decode error unless its response names
    // an XML type and its body has something, which Blink then parses,
    // whatever it holds. The Page builds no instance tree of it, so nothing
    // reads the body.
    if (!passed_integrity_checks_ &&
        IsStableFeatureEnabled(
            bindings::RuntimeFeature::kCSSResourceIntegrityEnforcement)) {
      status_ = ResourceStatus::kLoadError;
    } else {
      status_ = IsSvgDocumentMimeType(mime_type_) && !body_.empty()
                    ? ResourceStatus::kCached
                    : ResourceStatus::kDecodeError;
    }
    body_.clear();
    body_.shrink_to_fit();
  } else {
    status_ = ResourceStatus::kCached;
  }
  for (ResourceClient* client : clients_.ToVector()) {
    if (client) {
      client->NotifyFinished(*this);
    }
  }
}

}  // namespace mitto
