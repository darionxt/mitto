// Copyright (C) 1998 Lars Knoll (knoll@mpi-hd.mpg.de)
// Copyright (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2002 Waldo Bastian (bastian@kde.org)
// Copyright (C) 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2001 Dirk Mueller <mueller@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// Copyright 2014 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2009 Google Inc. All rights reserved.
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2009 Torch Mobile, Inc.
// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/resource.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/check.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/memory/ref_counted_memory.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/dom/document.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/execution_context.h"
#include "mitto/dom/pending_script.h"
#include "mitto/dom/resource_fetcher.h"
#include "mitto/dom/svg_resource_document.h"
#include "mitto/dom/window_task.h"
#include "mitto/encoding/content_type.h"
#include "mitto/encoding/text_resource_decoder.h"
#include "mitto/encoding/text_resource_decoder_builder.h"
#include "mitto/fonts/font_custom_platform_data.h"
#include "mitto/header_rules.h"
#include "mitto/mime_types.h"
#include "mitto/web_fonts/web_font_decoder.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"

namespace mitto {
namespace {

// kMaximumLengthOfBOM: how much of a script's body the streamer waits for,
// which may hold a byte order mark.
constexpr size_t kMaximumLengthOfBom = 4;

// FontResource's durations of the periods of font-display:
// https://drafts.csswg.org/css-fonts-4/#font-display-desc
constexpr base::TimeDelta kFontLoadWaitShort = base::Milliseconds(100);
constexpr base::TimeDelta kFontLoadWaitLong = base::Milliseconds(3000);

// The Page's features, or those of stable with no isolate that has the
// bindings' data.
bindings::RuntimeFeatureSet FeaturesOfPage() {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return features ? *features : bindings::RuntimeFeatureSet::Stable();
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

// ParseDateValueInHeader(): the date of header `name`, by the formats of RFC
// 2616, where an Expires of "0" has expired.
std::optional<base::Time> DateHeader(const FetchResponseHead& response,
                                     std::string_view name) {
  const std::string value = HeaderField(response.headers, name);
  if (value.empty()) {
    return std::nullopt;
  }
  if (name == "expires" && value == "0") {
    return base::Time::Min();
  }
  base::Time date;
  if (!base::Time::FromUTCString(value.c_str(), &date) || date.is_max()) {
    return std::nullopt;
  }
  return date;
}

// RFC 2616's 13.2.3, as Blink's CurrentAge() reckons it, with no allowance for
// latency.
base::TimeDelta CurrentAge(const FetchResponseHead& response,
                           base::Time response_time) {
  const std::optional<base::Time> date = DateHeader(response, "date");
  base::TimeDelta apparent_age;
  if (date && response_time >= *date) {
    apparent_age = response_time - *date;
  }
  double age_seconds = 0;
  const std::string age = HeaderField(response.headers, "age");
  const base::TimeDelta corrected_received_age =
      base::StringToDouble(age, &age_seconds)
          ? std::max(apparent_age, base::Seconds(age_seconds))
          : apparent_age;
  return corrected_received_age + (base::Time::Now() - response_time);
}

// RFC 2616's 13.2.4, as Blink's FreshnessLifetime() reckons it.
base::TimeDelta FreshnessLifetime(const FetchResponseHead& response,
                                  const CacheControlDirectives& cache_control,
                                  base::Time response_time) {
  const GURL url(response.url);
  // On desktop, local files should be reloaded in case they change.
  if (url.SchemeIsFile()) {
    return base::TimeDelta();
  }
  // Cache other non-http / non-filesystem resources liberally.
  if (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIsFileSystem()) {
    return base::TimeDelta::Max();
  }
  if (cache_control.max_age) {
    return *cache_control.max_age;
  }
  const std::optional<base::Time> expires = DateHeader(response, "expires");
  const std::optional<base::Time> date = DateHeader(response, "date");
  const base::Time creation_time = date.value_or(response_time);
  if (expires) {
    return *expires - creation_time;
  }
  if (const std::optional<base::Time> last_modified =
          DateHeader(response, "last-modified")) {
    return (creation_time - *last_modified) * 0.1;
  }
  // If no cache headers are present, the specification leaves the decision to
  // the UA. Other browsers seem to opt for 0.
  return base::TimeDelta();
}

uint64_t NextNumber() {
  static uint64_t last_number = 0;
  return ++last_number;
}

}  // namespace

bool IntegritySetsEqual(const IntegrityMetadataSet& a,
                        const IntegrityMetadataSet& b) {
  return SameMetadata(a.hashes, b.hashes) &&
         SameMetadata(a.public_keys, b.public_keys);
}

bool ResourceClient::MayShowImage() const {
  return false;
}

ImageVisibility ResourceClient::GetImageVisibility() const {
  return ImageVisibility::kNotVisible;
}

Resource::Resource(ResourceType type,
                   GURL url,
                   FetchMode mode,
                   FetchCredentialsMode credentials)
    : type_(type),
      url_(std::move(url)),
      mode_(mode),
      credentials_(credentials),
      number_(NextNumber()) {}

Resource::~Resource() = default;

void Resource::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(clients_);
  visitor->Trace(fetcher_);
  visitor->Trace(svg_document_);
}

void Resource::AddClient(ResourceClient* client) {
  clients_.push_back(client);
  // A client of a resource that has ended hears of it at once, as Blink's
  // ImageResourceContent::AddObserver() tells it. One whose end the others
  // still have to hear of tells it with them.
  if (has_untold_end_) {
    return;
  }
  if (IsLoaded()) {
    client->NotifyFinished(*this);
    return;
  }
  // FontResource::DidAddClient().
  if (load_limit_ == FontLoadLimit::kShortLimitExceeded ||
      load_limit_ == FontLoadLimit::kLongLimitExceeded) {
    client->FontLoadShortLimitExceeded(*this);
  }
  if (load_limit_ == FontLoadLimit::kLongLimitExceeded) {
    client->FontLoadLongLimitExceeded(*this);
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

void Resource::DidChangePriority(FetchPriority priority) {
  priority_ = priority;
  if (priority_callback_) {
    priority_callback_.Run(priority);
  }
}

bool Resource::MayShowImage() const {
  return std::ranges::any_of(clients_.ToVector(),
                             [](const ResourceClient* client) {
                               return client && client->MayShowImage();
                             });
}

ImageVisibility Resource::GetImageVisibility() const {
  ImageVisibility visibility = ImageVisibility::kNotVisible;
  for (const ResourceClient* const client : clients_.ToVector()) {
    if (client) {
      visibility = std::max(visibility, client->GetImageVisibility());
    }
  }
  return visibility;
}

bool Resource::HasClients() const {
  return std::ranges::any_of(clients_.ToStdVector(),
                             [](ResourceClient* client) { return client; });
}

void Resource::Block() {
  blocked_ = true;
  Finish(kBlockedByClient);
}

void Resource::ResponseReceived(FetchResponseHead head, std::string mime_type) {
  response_time_ = base::Time::Now();
  response_ = std::move(head);
  mime_type_ = std::move(mime_type);
  // ImageResource::ResponseReceived(): a MultipartImageResourceParser takes
  // a stream with a boundary, and one without loads as any image does.
  image_in_parts_ =
      type_ == ResourceType::kImage &&
      mime_type_ == "multipart/x-mixed-replace" &&
      !ParseMultipartBoundary(HeaderField(response_.headers, "content-type"))
           .empty();
  for (ResourceClient* client : clients_.ToVector()) {
    if (client) {
      client->ResponseReceived(*this);
    }
  }
}

bool Resource::ShouldIgnoreHTTPStatusCodeErrors() const {
  // ImageResource's and RawResource's, a text track's too.
  return type_ == ResourceType::kImage || type_ == ResourceType::kRaw ||
         type_ == ResourceType::kTextTrack;
}

bool Resource::StatusFailsLoad() const {
  return response_.status >= 400 && !ShouldIgnoreHTTPStatusCodeErrors();
}

bool Resource::ProcessorHoldsResponse() const {
  // A document's BackgroundURLLoader loads a resource of an http: or https:
  // URL, which alone has a status to fail it.
  if (!url_.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  // FontResource::BackgroundFontProcessor drains all of the body before the
  // response goes to Blink.
  if (type_ == ResourceType::kFont) {
    return true;
  }
  if (type_ != ResourceType::kScript) {
    return false;
  }
  // BackgroundProcessor::MaybeStartProcessingResponse(): a module script's
  // response whose MIME type is no JavaScript one goes to Blink at once.
  if (streams_as_module_ && !IsSupportedJavaScriptMimeType(mime_type_)) {
    return false;
  }
  // ScriptResource's streamer waits for the first 4 bytes of the body, and
  // then lets a response of an encoding that V8 does not stream go to Blink
  // while the body loads.
  return streamer_takes_encoding_.value_or(true);
}

bool Resource::StreamerTakesEncoding() const {
  // The encoding of its request, unless its response's charset or a byte
  // order mark names another, as the script's decoder takes them, and
  // ScriptStreamer::ConvertEncoding() streams only UTF-8 and windows-1252,
  // which ISO-8859-1 and US-ASCII name too.
  const std::unique_ptr<TextResourceDecoder> decoder =
      BuildClassicScriptDecoder(
          charset_,
          GetMimeTypeAndCharset(HeaderField(response_.headers, "content-type"))
              .charset);
  decoder->Decode(base::as_byte_span(body_).first(kMaximumLengthOfBom));
  return decoder->encoding() == "UTF-8" ||
         decoder->encoding() == "windows-1252";
}

bool Resource::ShouldRevalidateStaleResponse() const {
  // A streamed script's or a font's response reaches Blink only once all of
  // its body has, so one that still loads has none to go by.
  if (IsLoading() && ProcessorHoldsResponse()) {
    return false;
  }
  const CacheControlDirectives cache_control = ParseCacheControlDirectives(
      HeaderField(response_.headers, "cache-control"));
  // CacheControlStaleWhileRevalidate(): none, or a negative one, is 0.
  if (!cache_control.stale_while_revalidate ||
      !cache_control.stale_while_revalidate->is_positive()) {
    return false;
  }
  return CurrentAge(response_, response_time_) >
         FreshnessLifetime(response_, cache_control, response_time_);
}

void Resource::AppendData(const std::string& bytes) {
  AppendBody(bytes);
  NotifyDataReceived();
}

bool Resource::AppendDataFromLoader(const std::string& bytes) {
  AppendBody(bytes);
  // Only the start of the body decides, so a decoder that took it once takes
  // it on, as BitmapImage keeps the decoder it made. An SVGImage gets nothing
  // before the end, and Blink's MultipartImageResourceParser hands the
  // decoders only the parts of a stream that it splits, which the Page does
  // not.
  if (type_ == ResourceType::kImage && mime_type_ != "image/svg+xml" &&
      !image_in_parts_ &&
      SniffLoadingImage(body_) == LoadingImageSniff::kNoDecoder) {
    return false;
  }
  NotifyDataReceived();
  return true;
}

void Resource::AppendBody(const std::string& bytes) {
  // PreloadHelper::StartPreload() fetches a text track with
  // kDoNotBufferData, and nothing in a Page reads one, so its body goes.
  if (type_ != ResourceType::kTextTrack) {
    body_ += bytes;
  }
  if (type_ == ResourceType::kScript && !streamer_takes_encoding_ &&
      body_.size() >= kMaximumLengthOfBom) {
    streamer_takes_encoding_ = StreamerTakesEncoding();
  }
}

void Resource::NotifyDataReceived() {
  for (ResourceClient* client : clients_.ToVector()) {
    if (client) {
      client->DataReceived(*this);
    }
  }
}

uint64_t Resource::ContentSizeForEntropy() const {
  const int64_t length = ExpectedContentLength(response_);
  return length > 0 ? static_cast<uint64_t>(length) : image_size_;
}

void Resource::Finish(int net_error) {
  if (!IsLoading()) {
    return;
  }
  load_end_ = base::TimeTicks::Now();
  // ResourceLoader::DidReceiveResponse(), for a resource whose head a
  // background processor held until all of its body had come: a status of
  // 400 or more fails a resource that does not ignore it.
  if (!net_error && StatusFailsLoad()) {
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
    image_ = ReadImageHeader(body_, mime_type_, FeaturesOfPage());
    status_ = image_ ? ResourceStatus::kCached : ResourceStatus::kDecodeError;
    image_size_ = body_.size();
    // The Page decodes no pixels, so nothing reads the body again.
    body_.clear();
    body_.shrink_to_fit();
  } else if (type_ == ResourceType::kSVGDocument) {
    // SVGDocumentResource::Finish(): with CSSResourceIntegrityEnforcement, an
    // SVG document whose body fails its checks fails as a load error, and
    // then, in UpdateContent(), as a decode error unless its response names
    // an XML type and its body has something, which Blink then parses,
    // whatever it holds, and the Page once a <use> looks into it.
    if (!passed_integrity_checks_ &&
        FeaturesOfPage().IsEnabled(
            bindings::RuntimeFeature::kCSSResourceIntegrityEnforcement)) {
      status_ = ResourceStatus::kLoadError;
    } else {
      status_ = IsSvgDocumentMimeType(mime_type_) && !body_.empty()
                    ? ResourceStatus::kCached
                    : ResourceStatus::kDecodeError;
    }
    if (status_ != ResourceStatus::kCached) {
      body_.clear();
      body_.shrink_to_fit();
    }
  } else {
    status_ = ResourceStatus::kCached;
  }
  NotifyFinished();
}

void Resource::FinishAsDecodeError() {
  if (!IsLoading()) {
    return;
  }
  status_ = ResourceStatus::kDecodeError;
  passed_integrity_checks_ = false;
  body_.clear();
  body_.shrink_to_fit();
  NotifyFinished();
}

Document* Resource::GetSvgDocument(Document& user) {
  DCHECK(type_ == ResourceType::kSVGDocument);
  if (!svg_document_ && IsLoaded() && !ErrorOccurred()) {
    svg_document_ = &ParseSvgResourceDocument(body_, GURL(response_.url), user);
    body_.clear();
    body_.shrink_to_fit();
  }
  return svg_document_.Get();
}

const scoped_refptr<const fonts::FontCustomPlatformData>&
Resource::GetCustomFontData() {
  DCHECK(type_ == ResourceType::kFont);
  if (font_ || ErrorOccurred() || !IsLoaded()) {
    return font_;
  }
  if (!body_.empty()) {
    auto file = fonts::DecodeWebFont(base::as_byte_span(body_));
    if (file.has_value()) {
      font_ = fonts::FontCustomPlatformData::Create(*std::move(file));
    } else {
      ots_parsing_message_ = std::move(file).error();
    }
  }
  if (!font_) {
    status_ = ResourceStatus::kDecodeError;
  }
  body_.clear();
  body_.shrink_to_fit();
  return font_;
}

void Resource::StartLoadLimitTimersIfNecessary(ExecutionContext& context) {
  if (!IsLoading() || load_limit_ != FontLoadLimit::kLoadNotStarted) {
    return;
  }
  load_limit_ = FontLoadLimit::kUnderLimit;
  for (const auto [limit, delay] :
       {std::pair(FontLoadLimit::kShortLimitExceeded, kFontLoadWaitShort),
        std::pair(FontLoadLimit::kLongLimitExceeded, kFontLoadWaitLong)}) {
    PostDelayedTaskInContext(
        &context, TaskType::kInternalLoading,
        base::BindOnce(
            [](const cppgc::WeakPersistent<Resource>& resource,
               FontLoadLimit limit) {
              if (resource && resource->IsLoading()) {
                resource->DidPassLoadLimit(limit);
              }
            },
            cppgc::WeakPersistent<Resource>(this), limit),
        delay);
  }
}

void Resource::DidPassLoadLimit(FontLoadLimit limit) {
  load_limit_ = limit;
  for (ResourceClient* client : clients_.ToVector()) {
    if (!client) {
      continue;
    }
    if (limit == FontLoadLimit::kShortLimitExceeded) {
      client->FontLoadShortLimitExceeded(*this);
    } else {
      client->FontLoadLongLimitExceeded(*this);
    }
  }
}

void Resource::DeferLoad(LoadStarter start_load) {
  DCHECK(IsLoading());
  status_ = ResourceStatus::kNotStarted;
  start_load_ = std::move(start_load);
}

void Resource::StartLoadIfNeeded(bool load_blocking) {
  ResourceFetcher* const fetcher = fetcher_.Get();
  if (!StillNeedsLoad() || !fetcher || !fetcher->MayStartLoads()) {
    return;
  }
  status_ = ResourceStatus::kPending;
  const base::AutoReset<bool> starting(&is_starting_load_, true);
  std::move(start_load_).Run(*fetcher, *this, load_blocking);
}

void Resource::NotifyFinished() {
  // A load that ends as it starts, such as that of a data: URL, tells them from
  // a task, as ResourceLoader::RequestAsynchronously() has it. So none hears of
  // an end while the style engine or layout runs, which start fonts' loads.
  if (is_starting_load_) {
    if (ResourceFetcher* const fetcher = fetcher_.Get()) {
      has_untold_end_ = true;
      fetcher->PostTask(base::BindOnce(
          [](const cppgc::Persistent<Resource>& resource) {
            resource->has_untold_end_ = false;
            resource->NotifyFinished();
          },
          cppgc::Persistent<Resource>(this)));
    }
    return;
  }
  if (type_ == ResourceType::kImage) {
    if (ResourceFetcher* const fetcher = fetcher_.Get()) {
      fetcher->DidLoadImage(*this);
    }
  }
  for (ResourceClient* client : clients_.ToVector()) {
    if (client) {
      client->NotifyFinished(*this);
    }
  }
}

}  // namespace mitto
